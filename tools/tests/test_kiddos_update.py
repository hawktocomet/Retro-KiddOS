import pathlib
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import kiddos_install as installer
import kiddos_update


def physical_card(path="/dev/mmcblk0", removable=True):
    return {
        "path": path,
        "type": "disk",
        "tran": "mmc",
        "rm": removable,
        "ro": False,
        "size": 16 * 1024**3,
        "log-sec": 512,
        "mountpoints": [],
        "children": [
            {"path": path + "p1", "type": "part", "partn": 1,
             "label": "RETROPIXEL", "fstype": "vfat", "mountpoints": []},
            {"path": path + "p2", "type": "part", "partn": 2,
             "label": "STORAGE", "fstype": "ext4", "mountpoints": []},
            {"path": path + "p3", "type": "part", "partn": 3,
             "label": "GAMES", "fstype": "exfat", "mountpoints": []},
        ],
    }


class CommandLineUpdateTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        self.source = self.root / "kiddos-os-update.zip"
        with zipfile.ZipFile(self.source, "w") as archive:
            archive.writestr("manifest.json", "{}")
        self.target_rows = [physical_card()]

    def test_resolve_explicit_physical_card_and_validate_layout(self):
        with patch.object(installer, "linux_partitions") as layout:
            target = kiddos_update.resolve_target("/dev/mmcblk0", self.target_rows)
        self.assertEqual(target["id"], "/dev/mmcblk0")
        layout.assert_called_once_with(target)

    def test_loop_and_fixed_disks_are_rejected(self):
        loop = physical_card("/dev/loop7", removable=False)
        loop["tran"] = ""
        loop["type"] = "loop"
        fixed = physical_card("/dev/sda", removable=False)
        fixed["tran"] = "sata"
        with patch.object(installer, "linux_partitions") as layout:
            for path, rows in (("/dev/loop7", [loop]), ("/dev/sda", [fixed])):
                with self.assertRaisesRegex(RuntimeError, "removable physical disk"):
                    kiddos_update.resolve_target(path, rows)
        layout.assert_not_called()

    def test_incoherent_bundle_fails_before_card_discovery(self):
        with patch.object(kiddos_update.bundle_ops, "read_manifest",
                          side_effect=RuntimeError("coherence failure")), \
             patch.object(installer, "linux_rows") as rows:
            with self.assertRaisesRegex(RuntimeError, "coherence failure"):
                kiddos_update.update_device("/dev/mmcblk0", self.source)
        rows.assert_not_called()

    def test_update_reuses_guarded_installer_with_backup_default(self):
        with patch.object(kiddos_update.bundle_ops, "read_manifest", return_value={}), \
             patch.object(installer, "linux_rows", return_value=self.target_rows), \
             patch.object(installer, "linux_partitions"), \
             patch.object(installer, "linux_update") as guarded_update:
            kiddos_update.update_device(
                "/dev/mmcblk0", self.source, owner=1000)
        guarded_update.assert_called_once()
        args, kwargs = guarded_update.call_args
        self.assertEqual(args[0]["id"], "/dev/mmcblk0")
        self.assertEqual(args[1], self.source.resolve())
        self.assertEqual(args[2], kiddos_update.default_backup_dir(1000))
        self.assertTrue(args[3])
        self.assertEqual(args[4], 1000)
        self.assertEqual(kwargs["notify"], kiddos_update.print_progress)

    def test_cli_backup_opt_out_is_explicit(self):
        with patch.object(kiddos_update.os, "geteuid", return_value=0), \
             patch.object(kiddos_update, "invoking_uid", return_value=1000), \
             patch.object(kiddos_update, "update_device") as update:
            result = kiddos_update.main([
                "/dev/mmcblk0", str(self.source), "--no-backup"])
        self.assertEqual(result, 0)
        self.assertEqual(update.call_args.args[3], False)


if __name__ == "__main__":
    unittest.main()
