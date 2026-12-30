import copy
import hashlib
import io
import json
import pathlib
import queue
import stat
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import kiddos_card as card
import kiddos_os_bundle as bundle
import kiddos_media_packager as pack


def coherent_system_reader(embedded_ui=b'new'):
    inventory = json.dumps({
        'version': 1,
        'files': [{
            'path': '.kiddos/kiddos-ui',
            'sha256': hashlib.sha256(embedded_ui).hexdigest(),
            'size': len(embedded_ui),
            'mode': 0o755,
        }],
    }).encode()

    def read(_system, member):
        if member == bundle.SYSTEM_RUNTIME_INVENTORY:
            return inventory
        if member == bundle.SYSTEM_RUNTIME_UI:
            return embedded_ui
        raise AssertionError(member)
    return read


def record():
    def part(number, offset, size, type_, letter, label, fs):
        return dict(number=number, offset=offset, size=size, type=type_, letter=letter,
                    label=label, fs=fs, volume=f'volume{number}')
    return dict(number=2, identity='card-id', serial='card-serial', signature='123',
                pnp='USB\\card', size=262144, sector=512, parts=[
                    part(1, 4096, 4096, 12, 'E', 'RETROPIXEL', 'FAT32'),
                    part(2, 8192, 8192, 131, '', '', ''),
                    part(3, 16384, 16384, 7, 'F', 'GAMES', 'exFAT')])


class DiscoveryTests(unittest.TestCase):
    def test_only_complete_kiddos_disk(self):
        good = record()
        bad = copy.deepcopy(good)
        bad['parts'][0]['label'] = 'WINDOWS'
        bad['parts'][2]['label'] = 'DATA'
        self.assertEqual(len(card.windows_cards_from_records([good, bad], lambda _: True)), 1)
        self.assertEqual(card.windows_cards_from_records([good], lambda _: False), [])

    def test_changed_card_refused(self):
        original = card.windows_cards_from_records([record()], lambda _: True)[0]
        altered = record()
        altered['serial'] = 'other'
        with self.assertRaisesRegex(RuntimeError, 'changed'):
            card.revalidate_windows_card(original, lambda: card.windows_cards_from_records([altered], lambda _: True))

    def test_linux_discovery_requires_physical_three_partition_layout(self):
        def linux_disk(path='/dev/sdz', *, kind='disk', rm=1, transport='usb', parts=None):
            if parts is None:
                parts = [
                    {'path': path+'1', 'type': 'part', 'partn': 1, 'label': 'RETROPIXEL', 'fstype': 'vfat'},
                    {'path': path+'2', 'type': 'part', 'partn': 2, 'label': 'STORAGE', 'fstype': 'ext4'},
                    {'path': path+'3', 'type': 'part', 'partn': 3, 'label': 'GAMES', 'fstype': 'exfat', 'mountpoint': '/run/media/test/GAMES'},
                ]
            return {'path': path, 'type': kind, 'rm': rm, 'ro': 0, 'tran': transport,
                    'size': 64*1024**3, 'children': parts}

        template = linux_disk('/dev/loop7', kind='loop', rm=0, transport='', parts=None)
        fixed_virtual = linux_disk('/dev/nbd0', rm=0, transport='', parts=None)
        malformed = linux_disk('/dev/sdy')
        malformed['children'][1]['label'] = 'DATA'
        malformed['children'][2]['label'] = 'DATA'
        cards = pack.linux_handheld_cards([template, fixed_virtual, malformed, linux_disk()])
        self.assertEqual([c['dev'] for c in cards], ['/dev/sdz3'])
        self.assertEqual(cards[0]['disk'], '/dev/sdz')

    def test_linux_discovery_rejects_duplicate_games_labels(self):
        def linux_disk(path):
            return {'path': path, 'type': 'disk', 'rm': 1, 'ro': 0, 'tran': 'usb',
                    'size': 64*1024**3, 'children': [
                        {'path': path+'1', 'type': 'part', 'partn': 1, 'label': 'RETROPIXEL', 'fstype': 'vfat'},
                        {'path': path+'2', 'type': 'part', 'partn': 2, 'label': 'STORAGE', 'fstype': 'ext4'},
                        {'path': path+'3', 'type': 'part', 'partn': 3, 'label': 'GAMES', 'fstype': 'exfat'},
                    ]}
        self.assertEqual(pack.linux_handheld_cards([linux_disk('/dev/sdz'), linux_disk('/dev/sdy')]), [])

    def test_windows_discovery_rejects_duplicate_games_labels(self):
        first, second = record(), record()
        first['number'], second['number'] = 2, 3
        first['identity'], second['identity'] = 'first', 'second'
        self.assertEqual(card.windows_cards_from_records([first, second], lambda _: True), [])


class EjectTests(unittest.TestCase):
    def test_windows_updates_before_eject(self):
        app = object.__new__(pack.MediaManagerApp)
        app.q = queue.Queue()
        selected = {'boot_mp': 'E:', 'mp': 'F:'}
        events = []
        with patch.object(pack.os_bundle, 'apply_update', side_effect=lambda *a, **k: events.append('verified')), \
             patch.object(pack.card_ops, 'eject_windows_card', side_effect=lambda _: events.append('ejected')):
            app.run_windows_update(selected, 'update.zip', False)
        self.assertEqual(events, ['verified', 'ejected'])
        self.assertIn('safe to remove', list(app.q.queue)[-1][2])

    def test_failed_update_never_ejects(self):
        app = object.__new__(pack.MediaManagerApp)
        app.q = queue.Queue()
        with patch.object(pack.os_bundle, 'apply_update', side_effect=RuntimeError('verification failed')), \
             patch.object(pack.card_ops, 'eject_windows_card') as eject:
            app.run_windows_update({'boot_mp':'E:', 'mp':'F:'}, 'update.zip', False)
        eject.assert_not_called()
        self.assertEqual(list(app.q.queue)[-1], ('done', False, 'verification failed'))

    def test_eject_failure_reports_update_success_but_not_safe_removal(self):
        app = object.__new__(pack.MediaManagerApp)
        app.q = queue.Queue()
        with patch.object(pack.os_bundle, 'apply_update'), \
             patch.object(pack.card_ops, 'eject_windows_card', side_effect=RuntimeError('busy')):
            app.run_windows_update({'boot_mp':'E:', 'mp':'F:'}, 'update.zip', False)
        result = list(app.q.queue)[-1]
        self.assertTrue(result[1])
        self.assertIn('automatic eject failed', result[2])
        self.assertIn('Do not remove', result[2])


class LocalTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        self.boot = self.root / 'boot'
        self.games = self.root / 'games'
        self.boot.mkdir()
        self.games.mkdir()
        (self.games / '.kiddos').mkdir()
        self.roots = {'movies', 'tvshows', 'music', 'gba'}
        self.payload = self.root / 'media.zip'

    def change(self, removals=(), bundles=()):
        card.apply_media_changes(self.games, removals, bundles, self.roots, {'.mp4'},
                                 lambda: None, lambda *_: None)

    def test_auto_select_shared_platform_update(self):
        library = self.root / 'library'
        library.mkdir()
        workspace = self.root / 'workspace'
        self.assertEqual(pack.default_os_update(library, workspace, True), '')
        zip_path = library / 'kiddos-os-update.zip'
        zip_path.touch()
        raw = library / 'kiddos-os.img'
        raw.touch()
        self.assertEqual(pack.default_os_update(library, workspace, True), str(zip_path))
        self.assertEqual(pack.default_os_update(library, workspace, False), str(zip_path))
        self.assertEqual(pack.default_os_install(library, workspace), str(raw))

    def test_media_add_remove_preserves_runtime(self):
        with zipfile.ZipFile(self.payload, 'w') as z:
            z.writestr('tvshows/Show/Season 01/E01.mp4', b'video')
            z.writestr('tvshows/Show/poster.jpg', b'art')
        self.change(bundles=[self.payload])
        ep = self.games / 'tvshows/Show/Season 01/E01.mp4'
        self.assertEqual(ep.read_bytes(), b'video')
        self.change(removals=[{'label':'episode', 'paths':[ep], 'show_dir': self.games / 'tvshows/Show'}])
        self.assertFalse(ep.exists())
        self.assertTrue((self.games / '.kiddos').is_dir())

    def test_bad_bundle_prevents_removal(self):
        old = self.games / 'movies' / 'old.mp4'
        old.parent.mkdir()
        old.write_bytes(b'old')
        with zipfile.ZipFile(self.payload, 'w') as z:
            z.writestr('.kiddos/kiddos-ui', b'bad')
        with self.assertRaisesRegex(RuntimeError, 'Unsafe'):
            self.change([{'label':'old', 'paths':[old]}], [self.payload])
        self.assertEqual(old.read_bytes(), b'old')

    def test_outside_removal_rejected(self):
        old = self.root / 'other.mp4'
        old.write_bytes(b'old')
        with self.assertRaisesRegex(RuntimeError, 'outside'):
            self.change([{'label':'old', 'paths':[old]}])
        self.assertTrue(old.exists())

    def source_bundle(self):
        srcboot = self.root / 'newboot'
        srcgames = self.root / 'newgames'
        srcboot.mkdir()
        (srcgames / '.kiddos').mkdir(parents=True)
        for f in ('KERNEL', 'SYSTEM', 'rk3326-rppocket_v6_0-linux.dtb',
                  'logo.bmp', 'logo_kernel.bmp', 'post-sysroot.sh'):
            (srcboot / f).write_bytes(b'new')
            (self.boot / f).write_bytes(b'old')
        for f in ('kiddos-ui', 'retropixel-server'):
            (srcgames / '.kiddos' / f).write_bytes(b'new')
            (self.games / '.kiddos' / f).write_bytes(b'old')
            (srcgames / '.kiddos' / f).chmod(0o755)
            (self.games / '.kiddos' / f).chmod(0o755)
        media = self.games / 'movies'
        media.mkdir()
        (media / 'keep.mp4').write_bytes(b'keep')
        out = self.root / 'update.zip'
        with patch.object(bundle, 'read_squashfs_member',
                          side_effect=coherent_system_reader()):
            bundle.export_bundle(srcboot, srcgames, out)
        return out

    def apply_source(self, source, **kwargs):
        with patch.object(bundle, 'read_squashfs_member',
                          side_effect=coherent_system_reader()):
            return bundle.apply_update(source, self.boot, self.games, lambda: None,
                                       kwargs.pop('backup', lambda: None),
                                       kwargs.pop('report', lambda *_: None), **kwargs)

    def test_export_rejects_ui_that_differs_from_system_baseline(self):
        boot = self.root / 'mismatch-boot'
        games = self.root / 'mismatch-games'
        boot.mkdir()
        (games / '.kiddos').mkdir(parents=True)
        for name in ('KERNEL', 'SYSTEM'):
            (boot / name).write_bytes(b'new')
        (games / '.kiddos/kiddos-ui').write_bytes(b'new')
        (games / '.kiddos/retropixel-server').write_bytes(b'new')
        with patch.object(bundle, 'read_squashfs_member',
                          side_effect=coherent_system_reader(b'old')):
            with self.assertRaisesRegex(RuntimeError,
                                        'differs from the UI embedded in SYSTEM'):
                bundle.export_bundle(boot, games, self.root / 'bad-update.zip')

    def test_bundle_reader_rejects_inconsistent_ui_relationship(self):
        source = self.source_bundle()
        bad = self.root / 'bad-manifest.zip'
        with zipfile.ZipFile(source) as original:
            manifest = json.loads(original.read('manifest.json'))
            manifest['runtime_coherence']['ui_sha256'] = '0' * 64
            with zipfile.ZipFile(bad, 'w') as output:
                for name in original.namelist():
                    if name == 'manifest.json':
                        output.writestr(name, json.dumps(manifest))
                    else:
                        output.writestr(name, original.read(name))
        with zipfile.ZipFile(bad) as archive:
            with self.assertRaisesRegex(RuntimeError, 'coherence'):
                bundle.read_manifest(archive)

    def test_apply_rejects_payload_that_differs_from_embedded_system_ui(self):
        source = self.source_bundle()
        backup = unittest.mock.Mock()
        with patch.object(bundle, 'read_squashfs_member',
                          side_effect=coherent_system_reader(b'old')):
            with self.assertRaisesRegex(RuntimeError,
                                        'differs from the UI embedded in SYSTEM'):
                bundle.apply_update(source, self.boot, self.games, lambda: None,
                                    backup, lambda *_: None)
        backup.assert_not_called()
        self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'old')
        self.assertEqual((self.games / '.kiddos/kiddos-ui').read_bytes(), b'old')

    def test_os_update_preserves_media_and_verifies_backup_first(self):
        src = self.source_bundle()
        def backup():
            self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'old')
        self.apply_source(src, backup=backup)
        self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'new')
        self.assertEqual(
            (self.boot / 'rk3326-rppocket_v6_0-linux.dtb').read_bytes(), b'new')
        self.assertEqual((self.boot / 'logo.bmp').read_bytes(), b'new')
        self.assertEqual((self.boot / 'logo_kernel.bmp').read_bytes(), b'new')
        self.assertEqual((self.boot / 'post-sysroot.sh').read_bytes(), b'new')
        self.assertEqual((self.games / '.kiddos/kiddos-ui').read_bytes(), b'new')
        self.assertEqual(stat.S_IMODE((self.games / '.kiddos/kiddos-ui').stat().st_mode), 0o755)
        self.assertEqual(stat.S_IMODE((self.games / '.kiddos/retropixel-server').stat().st_mode), 0o755)
        self.assertEqual((self.games / 'movies/keep.mp4').read_bytes(), b'keep')

    def test_failed_backup_does_not_change_existing_files(self):
        src = self.source_bundle()
        def backup():
            raise RuntimeError('backup failed')
        with self.assertRaisesRegex(RuntimeError, 'backup failed'):
            self.apply_source(src, backup=backup)
        self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'old')
        self.assertEqual((self.games / '.kiddos/kiddos-ui').read_bytes(), b'old')

    def test_commit_failure_rolls_back(self):
        src = self.source_bundle()
        real_install = bundle.install_item
        def fail_once(path, target):
            if target.name == 'SYSTEM' and 'new' in path.parts:
                raise OSError('write failed')
            return real_install(path, target)
        with patch.object(bundle, 'install_item', fail_once), self.assertRaisesRegex(OSError, 'write failed'):
            self.apply_source(src)
        self.assertEqual((self.boot / 'KERNEL').read_bytes(), b'old')
        self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'old')
        self.assertEqual((self.games / '.kiddos/kiddos-ui').read_bytes(), b'old')

    def test_no_room_for_duplicate_os_still_updates(self):
        src = self.source_bundle()
        workspace = self.root / 'host-backups'
        workspace.mkdir()
        real_usage = bundle.shutil.disk_usage
        def usage(path):
            if path in (self.boot, self.games):
                return real_usage(path)._replace(free=0)
            return real_usage(path)
        with patch.object(bundle.shutil, 'disk_usage', usage):
            self.apply_source(src, workspace=workspace)
        self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'new')
        self.assertEqual((self.games / '.kiddos/kiddos-ui').read_bytes(), b'new')
        self.assertEqual(list(workspace.iterdir()), [])

    def test_insufficient_final_space_leaves_originals(self):
        src = self.source_bundle()
        # Make existing files much smaller than the proposed replacement.
        (self.root/'newboot'/'SYSTEM').write_bytes(b'x'*65536)
        src.unlink()
        with patch.object(bundle, 'read_squashfs_member',
                          side_effect=coherent_system_reader()):
            bundle.export_bundle(self.root/'newboot', self.root/'newgames', src)
        real_usage = bundle.shutil.disk_usage
        def usage(path):
            if path in (self.boot, self.games):
                return real_usage(path)._replace(free=0)
            return real_usage(path)
        with patch.object(bundle.shutil, 'disk_usage', usage), self.assertRaisesRegex(RuntimeError, 'Insufficient final space'):
            self.apply_source(src)
        self.assertEqual((self.boot/'SYSTEM').read_bytes(), b'old')

    def test_rollback_failure_preserves_recovery_on_host(self):
        src = self.source_bundle()
        workspace = self.root/'backups'
        with patch.object(bundle, 'install_item', side_effect=OSError('failed')), self.assertRaisesRegex(RuntimeError, 'rollback failed'):
            self.apply_source(src, workspace=workspace)
        stage = next(workspace.glob('kiddos-os-recovery-*'))
        self.assertEqual((stage/'old'/'boot'/'KERNEL').read_bytes(), b'old')
        self.assertTrue((stage/'recovery.json').is_file())

    def test_storage_backup_reads_only_second_partition(self):
        d = record()
        raw = bytearray(d['size'])
        raw[510:512] = b'\x55\xaa'
        struct.pack_into('<I', raw, 440, int(d['signature']))
        for i, p in enumerate(d['parts']):
            off = 446 + 16*i
            raw[off+4] = p['type']
            struct.pack_into('<II', raw, off+8, p['offset']//512, p['size']//512)
        p = d['parts'][1]
        raw[p['offset']+1080:p['offset']+1082] = b'\x53\xef'
        out = bundle.backup_storage({'windows': d}, self.root / 'backup', lambda *a, **kw: io.BytesIO(raw))
        self.assertEqual(out.read_bytes(), raw[p['offset']:p['offset']+p['size']])

    def test_wrong_raw_card_rejected(self):
        with self.assertRaisesRegex(RuntimeError, 'MBR'):
            bundle.backup_storage({'windows': record()}, self.root / 'backup', lambda *a, **kw: io.BytesIO(bytes(32768)))


if __name__ == '__main__':
    unittest.main()
