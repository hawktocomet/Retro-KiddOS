"""Offline tests for factory compaction, prefix and fresh STORAGE policy."""
import contextlib
from copy import deepcopy
import importlib.util
import io
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("factory_audit", Path(__file__).parents[1] / "factory-audit.py")
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)
flash_spec = importlib.util.spec_from_file_location("flash_test_card", Path(__file__).parents[1] / "flash-test-card-linux.py")
flash = importlib.util.module_from_spec(flash_spec)
flash_spec.loader.exec_module(flash)


class FactoryAuditTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)

    def image(self, name, extra=0):
        path = self.root / name
        header = bytearray(512)
        header[510:] = b"\x55\xaa"
        for index, (kind, first, size) in enumerate(audit.PARTITIONS):
            offset = 446 + index * 16
            header[offset + 4] = kind
            struct.pack_into("<II", header, offset + 8, first, size)
        with path.open("wb") as stream:
            stream.write(header)
            stream.truncate(audit.IMAGE_BYTES + extra)
        return path

    def test_only_zero_tail_is_trimmed(self):
        image = self.image("zero.img", 1024)
        audit.compact(image, 7948206080)
        self.assertEqual(image.stat().st_size, audit.IMAGE_BYTES)
        image = self.image("nonzero.img", 1024)
        with image.open("r+b") as stream:
            stream.seek(-1, 2)
            stream.write(b"X")
        with self.assertRaisesRegex(ValueError, "Nonzero bytes"):
            audit.compact(image, 7948206080)
        self.assertEqual(image.stat().st_size, audit.IMAGE_BYTES + 1024)

    def test_rejects_smaller_card_and_extra_partitions(self):
        image = self.image("layout.img")
        with self.assertRaisesRegex(ValueError, "too small"):
            audit.compact(image, audit.IMAGE_BYTES - 512)
        with image.open("r+b") as stream:
            stream.seek(446 + 2 * 16 + 4)
            stream.write(b"\x07")
        with self.assertRaisesRegex(ValueError, "third or fourth"):
            audit.image_layout(image)

    def test_prefix_boot_payload_must_be_identical(self):
        stock = self.image("stock.img")
        result = self.image("result.img")
        with contextlib.redirect_stdout(io.StringIO()):
            audit.boot_prefix(result, stock)
        with result.open("r+b") as stream:
            stream.seek(32768)
            stream.write(b"changed")
        with self.assertRaisesRegex(ValueError, "boot area differs"):
            audit.boot_prefix(result, stock)

    def test_storage_requires_firstboot_markers(self):
        partition = self.root / "storage.ext4"
        source = self.root / "fixture"
        source.mkdir()
        (source / ".please_resize_me").touch()
        (source / ".kiddos-firstboot-resize-state").write_bytes(audit.RESIZE_STATE)
        subprocess.run(["mkfs.ext4", "-q", "-d", str(source), str(partition), "512M"], check=True)
        audit.storage(partition)
        subprocess.run(["debugfs", "-w", "-R", "rm /.please_resize_me", str(partition)],
                       check=True, capture_output=True)
        with self.assertRaisesRegex(ValueError, "lacks its first-boot"):
            audit.storage(partition)

    def test_capacity_layout_fills_growing_card_without_green_geometry(self):
        for card_bytes in (8_000_000_000, 32_000_000_000, 64_000_000_000):
            layout = audit.card_layout(card_bytes)
            self.assertEqual(layout["games_start"], 6_324_224)
            self.assertEqual(layout["games_sectors"],
                             card_bytes // audit.SECTOR - layout["games_start"])
            self.assertEqual(layout["storage_initial_sectors"], 1_048_576)
        with self.assertRaisesRegex(ValueError, "too small"):
            audit.card_layout(audit.MIN_CARD_BYTES - audit.SECTOR)
        with self.assertRaisesRegex(ValueError, "MBR"):
            audit.card_layout((audit.MAX_MBR_SECTORS + 1) * audit.SECTOR)

    def test_flash_identity_blocks_duplicate_wrong_and_mounted_disks(self):
        target = Path("/dev/sdz")
        by_id = Path("/dev/disk/by-id/usb-SD_MMC_verified-0:0")
        metadata = {
            "sysfs_block_path": "/sys/devices/pci0000:00/usb1/1-2/block/sdz",
            "sysfs_device_path": "/sys/devices/pci0000:00/usb1/1-2/host0/target0:0:0/0:0:0:0",
            "sysfs_type": "", "sysfs_removable": "1",
            "sysfs_device_removable": "1", "sysfs_serial": "verified",
            "sysfs_name": "SD/MMC",
            "udev": {"ID_BUS": "usb", "ID_SERIAL_SHORT": "verified"},
        }
        disk = {"name": str(target), "type": "disk", "tran": "usb", "size": 8_000_000_000,
                "serial": "verified", "ro": False, "rm": True, "log-sec": 512,
                "pttype": "dos", "model": "SD/MMC", "mountpoints": [None],
                "children": [{"type": "part", "fstype": "vfat", "parttype": "0xc", "mountpoints": [None]}]}
        self.assertEqual(flash.select_card([disk], "verified", target, "usb",
                                           by_id=by_id, metadata=metadata), disk)
        for records, serial in (([disk, disk], "verified"), ([disk], "wrong")):
            with self.assertRaisesRegex(ValueError, "unavailable or ambiguous"):
                flash.select_card(records, serial, target, "usb", by_id=by_id,
                                  metadata=metadata)
        mounted = deepcopy(disk)
        mounted["children"][0]["mountpoints"] = ["/media/disposable"]
        with self.assertRaisesRegex(ValueError, "mounted or in use"):
            flash.select_card([mounted], "verified", target, "usb",
                              by_id=by_id, metadata=metadata)


if __name__ == "__main__":
    unittest.main()
