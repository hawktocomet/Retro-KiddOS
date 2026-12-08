import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from types import SimpleNamespace

from kiddos_manager.sync import Volume
from kiddos_manager.volumes import linux_volumes, safe_remove, validate_library_root, verify_binding


def inventory(root, *, serial="reader-serial-01", transport="usb", removable=True,
              mount=True, games_uuid="FF77-FE05"):
    return {"blockdevices": [{
        "type": "disk", "path": "/dev/sdz", "size": 7_948_206_080,
        "model": "Test SD reader", "serial": serial, "wwn": None,
        "tran": transport, "rm": removable, "ro": False,
        "children": [
            {"type": "part", "partn": 1, "start": 32_768, "fstype": "vfat", "label": "RETROPIXEL"},
            {"type": "part", "partn": 2, "start": 4_227_072, "fstype": "ext4", "label": "STORAGE"},
            {"type": "part", "partn": 3, "fstype": "exfat", "label": "GAMES",
             "start": 6_324_224, "uuid": games_uuid,
             "mountpoints": [str(root)] if mount else []},
        ],
    }]}


class LinuxVolumeTests(unittest.TestCase):
    def test_only_identifiable_mounted_kiddos_removable_volume_is_returned(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            result = linux_volumes(inventory(root))
            self.assertEqual(len(result), 1)
            self.assertEqual(result[0].root, root)
            self.assertEqual(result[0].device, Path("/dev/sdz"))
            self.assertTrue(result[0].token.startswith("linux:"))
            self.assertNotIn("reader-serial-01", result[0].token)

            self.assertEqual(linux_volumes(inventory(root, serial="")), [])
            self.assertEqual(linux_volumes(inventory(root, mount=False)), [])
            self.assertEqual(linux_volumes(inventory(root, removable=False)), [])
            self.assertEqual(linux_volumes(inventory(root, games_uuid="other-volume")), [])
            self.assertEqual(linux_volumes(inventory(root, transport="nvme", removable=False)), [])

    def test_binding_is_revalidated_and_safe_remove_is_explicit(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            original = linux_volumes(inventory(root))[0]
            replacement = linux_volumes(inventory(root, serial="different-reader"))[0]
            with patch("kiddos_manager.volumes.linux_volumes", return_value=[replacement]):
                with self.assertRaisesRegex(ValueError, "identity or mount changed"):
                    verify_binding(original)

            with patch("kiddos_manager.volumes.verify_binding") as check, \
                 patch("kiddos_manager.volumes.shutil.which", return_value="/usr/bin/udisksctl"), \
                 patch("kiddos_manager.volumes.subprocess.run") as run:
                safe_remove(original)
            check.assert_called_once_with(original)
            self.assertEqual(run.call_args.args[0], [
                "udisksctl", "power-off", "--block-device", "/dev/sdz"
            ])

    def test_library_root_requires_local_fixed_storage(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            findmnt = SimpleNamespace(stdout=json.dumps({"filesystems": [{
                "target": str(root), "source": "/dev/nvme0n1p2[/@home]", "fstype": "btrfs"
            }]}))
            local = SimpleNamespace(stdout="part 0 nvme\ndisk 0 nvme\n")
            with patch("kiddos_manager.volumes.subprocess.run", side_effect=[findmnt, local]):
                validate_library_root(root)

            removable = SimpleNamespace(stdout="part 0 usb\ndisk 1 usb\n")
            with patch("kiddos_manager.volumes.subprocess.run", side_effect=[findmnt, removable]):
                with self.assertRaisesRegex(ValueError, "not a removable card"):
                    validate_library_root(root)

    def test_unsupported_library_filesystems_are_rejected(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            data = SimpleNamespace(stdout=json.dumps({"filesystems": [{
                "target": str(root), "source": "tmpfs", "fstype": "tmpfs"
            }]}))
            with patch("kiddos_manager.volumes.subprocess.run", return_value=data):
                with self.assertRaisesRegex(ValueError, "local disk"):
                    validate_library_root(root)


if __name__ == "__main__":
    unittest.main()
