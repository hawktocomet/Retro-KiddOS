"""Pass 10 SYSTEM-only packaging, migration, data preservation and rollback tests."""

import hashlib
import json
import pathlib
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import kiddos_os_bundle as bundle


def record(path, payload, mode, **extra):
    return {
        'path': path, 'size': len(payload), 'mode': mode,
        'sha256': hashlib.sha256(payload).hexdigest(), **extra,
    }


def system_reader_v3(include_game_overlay=True):
    direct = {
        '.kiddos/kiddos-ui': ('usr/bin/kiddos-ui', b'new-system-ui', 0o755),
        '.kiddos/kiddos-ui-launch': (
            'usr/libexec/kiddos-ui-launch', b'new-system-ui-launch', 0o755),
        '.kiddos/retropixel-server': (
            'usr/libexec/kiddos/retropixel-server', b'new-system-hardware', 0o755),
        '.kiddos/wifi_helper.py': (
            'usr/libexec/kiddos/wifi-helper', b'new-system-wifi-helper', 0o755),
        '.kiddos/libkiddos-system-overlay.so': (
            'usr/lib/kiddos/libkiddos-system-overlay.so',
            b'new-system-game-control-overlay', 0o755),
        '.kiddos-ui-assets/games.png': (
            'usr/share/kiddos/ui-assets/games.png', b'new-system-games-art', 0o644),
    }
    if not include_game_overlay:
        direct.pop('.kiddos/libkiddos-system-overlay.so')
    inventory = {'version': 2, 'files': [
        record(logical, data, mode, system_path=system_path)
        for logical, (system_path, data, mode) in direct.items()
    ]}
    old = {
        '.kiddos/kiddos-ui': (b'old-pass9-ui', 0o755),
        '.kiddos/retropixel-server': (b'old-hardware', 0o755),
        '.kiddos/wifi_helper.py': (b'old-wifi-helper', 0o755),
        '.kiddos/libkiddos-system-overlay.so': (b'old-pass8-game-overlay', 0o755),
        '.kiddos-ui-assets/games.png': (b'old-games-art', 0o644),
    }
    legacy = {'version': 1, 'files': [
        record(path, data, mode, release='pass9-profile')
        for path, (data, mode) in old.items()
    ]}
    members = {
        bundle.SYSTEM_RUNTIME_INVENTORY: json.dumps(inventory).encode(),
        bundle.SYSTEM_LEGACY_RUNTIME: json.dumps(legacy).encode(),
    }
    for _, (path, data, _) in direct.items():
        members[path] = data

    def read(_system, member):
        if member not in members:
            raise AssertionError(member)
        return members[member]

    return read, old, direct


class BundleV3Tests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = pathlib.Path(temporary.name)
        self.boot = self.root / 'boot'
        self.games = self.root / 'games'
        self.boot.mkdir()
        self.games.mkdir()
        (self.boot / 'KERNEL').write_bytes(b'kernel')
        (self.boot / 'SYSTEM').write_bytes(b'new-system-image')
        (self.games / 'movies').mkdir()
        (self.games / 'movies' / 'keep.mp4').write_bytes(b'user movie')
        (self.root / 'storage' / '.config' / 'kiddos').mkdir(parents=True)
        (self.root / 'storage' / '.config' / 'kiddos' / 'settings.json').write_bytes(b'user settings')
        self.reader, self.old, _ = system_reader_v3()

    def export_direct_bundle(self):
        output = self.root / 'pass10.zip'
        with patch.object(bundle, 'read_squashfs_member', side_effect=self.reader):
            bundle.export_bundle(self.boot, self.games, output)
        return output

    def test_system_only_bundle_migrates_matching_factory_files(self):
        (self.games / '.kiddos').mkdir()
        (self.games / '.kiddos-ui-assets').mkdir()
        for path, (payload, mode) in self.old.items():
            target = self.games / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(payload)
            target.chmod(mode)
        (self.games / '.kiddos' / 'custom-user-note').write_bytes(b'keep me')
        (self.games / '.kiddos-ui-assets' / 'custom-art.png').write_bytes(b'keep custom art')
        (self.games / '.kiddos' / 'modified-runtime-copy').write_bytes(b'unknown file')

        source = self.export_direct_bundle()
        with zipfile.ZipFile(source) as archive:
            files = bundle.read_manifest(archive)
            self.assertEqual(set(files), {'boot/KERNEL', 'boot/SYSTEM'})
            self.assertFalse(any(name.startswith('runtime/') for name in archive.namelist()))

        with patch.object(bundle, 'read_squashfs_member', side_effect=self.reader):
            bundle.apply_update(source, self.boot, self.games, lambda: None,
                                lambda: None, lambda *_: None,
                                workspace=self.root / 'host-workspace')

        for path in self.old:
            self.assertFalse((self.games / path).exists(), path)
        self.assertEqual((self.games / '.kiddos' / 'custom-user-note').read_bytes(), b'keep me')
        self.assertEqual((self.games / '.kiddos-ui-assets' / 'custom-art.png').read_bytes(),
                         b'keep custom art')
        self.assertEqual((self.games / '.kiddos' / 'modified-runtime-copy').read_bytes(),
                         b'unknown file')
        self.assertEqual((self.games / 'movies' / 'keep.mp4').read_bytes(), b'user movie')
        self.assertEqual((self.root / 'storage' / '.config' / 'kiddos' / 'settings.json').read_bytes(),
                         b'user settings')

    def test_system_only_export_rejects_inconsistent_system_payload(self):
        bad_reader, _, direct = system_reader_v3()

        def corrupted(system, member):
            if member == 'usr/bin/kiddos-ui':
                return b'corrupt'
            return bad_reader(system, member)

        with patch.object(bundle, 'read_squashfs_member', side_effect=corrupted):
            with self.assertRaisesRegex(RuntimeError, 'inventory is missing or inconsistent'):
                bundle.export_bundle(self.boot, self.games, self.root / 'bad.zip')

    def test_pass10_v3_without_overlay_inventory_remains_rollback_compatible(self):
        legacy_reader, _, _ = system_reader_v3(include_game_overlay=False)
        with patch.object(bundle, 'read_squashfs_member', side_effect=legacy_reader):
            result = bundle.verify_system_runtime_v3(self.boot / 'SYSTEM')
        self.assertEqual(len(result['legacy_runtime']), 5)

    def test_v2_pass8_bundle_rolls_back_after_v3_cleanup(self):
        source = self.export_direct_bundle()
        with patch.object(bundle, 'read_squashfs_member', side_effect=self.reader):
            bundle.apply_update(source, self.boot, self.games, lambda: None,
                                lambda: None, lambda *_: None,
                                workspace=self.root / 'host-workspace')

        old_ui = b'pass8-rollback-ui'
        old_hardware = b'pass8-rollback-hardware'
        legacy_inventory = {'version': 1, 'files': [
            record('.kiddos/kiddos-ui', old_ui, 0o755),
        ]}

        def legacy_reader(_system, member):
            if member == bundle.SYSTEM_RUNTIME_INVENTORY:
                return json.dumps(legacy_inventory).encode()
            if member == bundle.SYSTEM_RUNTIME_UI_V1:
                return old_ui
            raise AssertionError(member)

        old_boot = self.root / 'pass8-boot'
        old_games = self.root / 'pass8-games'
        old_boot.mkdir()
        old_games.mkdir()
        for name, content in (('KERNEL', b'pass8-kernel'), ('SYSTEM', b'pass8-system')):
            (old_boot / name).write_bytes(content)
        (old_games / '.kiddos').mkdir()
        for name, payload in (('kiddos-ui', old_ui), ('retropixel-server', old_hardware)):
            target = old_games / '.kiddos' / name
            target.write_bytes(payload)
            target.chmod(0o755)
        rollback = self.root / 'pass8.zip'
        with patch.object(bundle, 'read_squashfs_member', side_effect=legacy_reader):
            bundle.export_bundle(old_boot, old_games, rollback)
            bundle.apply_update(rollback, self.boot, self.games, lambda: None,
                                lambda: None, lambda *_: None,
                                workspace=self.root / 'host-workspace')

        self.assertEqual((self.games / '.kiddos' / 'kiddos-ui').read_bytes(), old_ui)
        self.assertEqual((self.games / '.kiddos' / 'retropixel-server').read_bytes(), old_hardware)
        self.assertEqual((self.games / 'movies' / 'keep.mp4').read_bytes(), b'user movie')


if __name__ == '__main__':
    unittest.main()
