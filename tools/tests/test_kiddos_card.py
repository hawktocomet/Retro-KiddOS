import copy
import io
import pathlib
import queue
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
        self.assertEqual(len(card.windows_cards_from_records([good, bad], lambda _: True)), 1)
        self.assertEqual(card.windows_cards_from_records([good], lambda _: False), [])

    def test_changed_card_refused(self):
        original = card.windows_cards_from_records([record()], lambda _: True)[0]
        altered = record()
        altered['serial'] = 'other'
        with self.assertRaisesRegex(RuntimeError, 'changed'):
            card.revalidate_windows_card(original, lambda: card.windows_cards_from_records([altered], lambda _: True))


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
        for f in ('KERNEL', 'SYSTEM'):
            (srcboot / f).write_bytes(b'new')
            (self.boot / f).write_bytes(b'old')
        for f in ('kiddos-ui', 'retropixel-server'):
            (srcgames / '.kiddos' / f).write_bytes(b'new')
            (self.games / '.kiddos' / f).write_bytes(b'old')
        media = self.games / 'movies'
        media.mkdir()
        (media / 'keep.mp4').write_bytes(b'keep')
        out = self.root / 'update.zip'
        bundle.export_bundle(srcboot, srcgames, out)
        return out

    def test_os_update_preserves_media_and_verifies_backup_first(self):
        src = self.source_bundle()
        def backup():
            self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'old')
        bundle.apply_update(src, self.boot, self.games, lambda: None, backup, lambda *_: None)
        self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'new')
        self.assertEqual((self.games / '.kiddos/kiddos-ui').read_bytes(), b'new')
        self.assertEqual((self.games / 'movies/keep.mp4').read_bytes(), b'keep')

    def test_failed_backup_does_not_change_existing_files(self):
        src = self.source_bundle()
        def backup():
            raise RuntimeError('backup failed')
        with self.assertRaisesRegex(RuntimeError, 'backup failed'):
            bundle.apply_update(src, self.boot, self.games, lambda: None, backup, lambda *_: None)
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
            bundle.apply_update(src, self.boot, self.games, lambda: None, lambda: None, lambda *_: None)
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
            bundle.apply_update(src, self.boot, self.games, lambda: None, lambda: None,
                                lambda *_: None, workspace=workspace)
        self.assertEqual((self.boot / 'SYSTEM').read_bytes(), b'new')
        self.assertEqual((self.games / '.kiddos/kiddos-ui').read_bytes(), b'new')
        self.assertEqual(list(workspace.iterdir()), [])

    def test_insufficient_final_space_leaves_originals(self):
        src = self.source_bundle()
        # Make existing files much smaller than the proposed replacement.
        (self.root/'newboot'/'SYSTEM').write_bytes(b'x'*65536)
        src.unlink()
        bundle.export_bundle(self.root/'newboot', self.root/'newgames', src)
        real_usage = bundle.shutil.disk_usage
        def usage(path):
            if path in (self.boot, self.games):
                return real_usage(path)._replace(free=0)
            return real_usage(path)
        with patch.object(bundle.shutil, 'disk_usage', usage), self.assertRaisesRegex(RuntimeError, 'Insufficient final space'):
            bundle.apply_update(src, self.boot, self.games, lambda: None, lambda: None, lambda *_: None)
        self.assertEqual((self.boot/'SYSTEM').read_bytes(), b'old')

    def test_rollback_failure_preserves_recovery_on_host(self):
        src = self.source_bundle()
        workspace = self.root/'backups'
        with patch.object(bundle, 'install_item', side_effect=OSError('failed')), self.assertRaisesRegex(RuntimeError, 'rollback failed'):
            bundle.apply_update(src, self.boot, self.games, lambda:None, lambda:None,
                                lambda *_:None, workspace=workspace)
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
