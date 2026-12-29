"""Headless installer qualification; never opens a real device."""
import pathlib
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import kiddos_install as installer


def disk(path='/dev/sdz', *, rm=True, mounts=None, child_type='part'):
    return {'path': path, 'type':'disk', 'tran':'usb', 'rm':rm, 'ro':False,
            'size': 12345678, 'model':'Reader', 'serial':'one', 'wwn':'', 'log-sec':512,
            'mountpoints':[], 'children':[{'path':path+'1','type':child_type,'mountpoints':mounts or []}]}


class InstallerTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        self.img = self.root / 'kiddos-os.img'
        self.raw = bytearray(32768)
        self.raw[510:512] = b'\x55\xaa'
        for n, (typ, start, count) in enumerate([(12, 8, 8), (131,16,16), (7,32,32)]):
            at = 446+16*n
            self.raw[at+4] = typ
            struct.pack_into('<II', self.raw, at+8, start, count)
        self.raw[8*512+82:8*512+90] = b'FAT32   '
        self.raw[16*512+1080:16*512+1082] = b'\x53\xef'
        self.raw[32*512+3:32*512+11] = b'EXFAT   '
        self.img.write_bytes(self.raw)

    def test_layout_checks(self):
        size, parts = installer.image_layout(self.img)
        self.assertEqual(size, len(self.raw))
        self.assertEqual([p['type'] for p in parts], [12,131,7])
        self.raw[446+16+4] = 7
        self.img.write_bytes(self.raw)
        with self.assertRaisesRegex(RuntimeError, 'partition types'):
            installer.image_layout(self.img)

    def test_full_write_and_readback_without_touching_tail(self):
        target = self.root/'fake-disk'
        target.write_bytes(b'X'*(len(self.raw)+512))
        with target.open('r+b', buffering=0) as handle:
            installer.stream_flash(self.img, handle, len(self.raw), lambda *_: None)
        self.assertEqual(target.read_bytes(), self.raw+b'X'*512)

    def test_corrupt_readback_fails(self):
        target = self.root/'fake-disk'
        target.write_bytes(bytes(len(self.raw)))
        with target.open('r+b', buffering=0) as handle:
            def corrupt():
                handle.seek(0)
                handle.write(b'bad')
            with self.assertRaisesRegex(RuntimeError, 'readback mismatch'):
                installer.stream_flash(self.img, handle, len(self.raw), lambda *_: None, corrupt)

    def test_linux_filters_system_and_fixed_disks(self):
        rows = [disk(), disk('/dev/sda', rm=False), disk('/dev/sdb', mounts=['/']),
                disk('/dev/sdc', mounts=['/home']), disk('/dev/sdd', child_type='crypt')]
        self.assertEqual([t['id'] for t in installer.linux_candidates(rows)], ['/dev/sdz'])

    def test_identity_change_refused(self):
        target = installer.linux_candidates([disk()])[0]
        changed = disk()
        changed['serial'] = 'different'
        with self.assertRaisesRegex(RuntimeError, 'changed'):
            installer.revalidate(target, installer.linux_candidates([changed]))

    def test_windows_offline_not_offered_as_initial_target(self):
        base = dict(number=1,size=123,sector=512,serial='one',pnp='id',model='reader',bus='SD',offline=True)
        self.assertEqual(installer.windows_candidates([base]), [])
        self.assertEqual(len(installer.windows_candidates([base], include_offline=True)), 1)

    def test_linux_finish_unmounts_then_flushes_and_rechecks(self):
        calls = []
        target = {'id': '/dev/sdz'}
        with patch.object(installer, 'unmount_linux', side_effect=lambda x: calls.append('unmount')), \
             patch.object(installer.os, 'sync', side_effect=lambda: calls.append('sync')), \
             patch.object(installer, 'run', side_effect=lambda *x: calls.append(x)), \
             patch.object(installer, 'linux_disk', return_value=disk()):
            installer.finish_linux_card(target)
        self.assertEqual(calls, ['unmount', 'sync', ('blockdev', '--flushbufs', '/dev/sdz')])

    def test_linux_finish_refuses_remounted_partition(self):
        target = {'id': '/dev/sdz'}
        with patch.object(installer, 'unmount_linux'), patch.object(installer.os, 'sync'), \
             patch.object(installer, 'run'), patch.object(installer, 'linux_disk', return_value=disk(mounts=['/run/media/user/GAMES'])):
            with self.assertRaisesRegex(RuntimeError, 'still mounted'):
                installer.finish_linux_card(target)

    def test_mount_failure_cannot_recursively_remove_card(self):
        with patch.object(installer, 'run', side_effect=[None, RuntimeError('unmount failed')]):
            with self.assertRaisesRegex(RuntimeError, 'unmount failed'):
                with installer.mounted('/dev/fake', 'ro') as root:
                    (root/'protected').write_text('data')
            self.assertTrue((root/'protected').exists())
            (root/'protected').unlink()
            root.rmdir()


if __name__ == '__main__':
    unittest.main()
