import importlib.util
import gzip
from contextlib import redirect_stdout
from hashlib import sha256
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
import artifact_policy

SCRIPT = TOOLS / "provision-compact.py"
SPEC = importlib.util.spec_from_file_location("kiddos_compact_provision", SCRIPT)
assert SPEC and SPEC.loader
PROVISION = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PROVISION)


class CompactProvisionSafetyTests(unittest.TestCase):
    def test_gzip_writer_overwrites_old_data_with_source_zeroes(self):
        payload = b"A" * 4096 + bytes(8192) + b"Z" * 1024
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "component.gz"
            with gzip.open(source, "wb") as output:
                output.write(payload)
            target = root / "target.img"
            target.write_bytes(b"\xa5" * (len(payload) + 512))
            fd = os.open(target, os.O_RDWR)
            try:
                written, tail_hash = PROVISION.write_gzip_component(
                    source, fd, 512, len(payload), sha256(payload).hexdigest()
                )
                self.assertEqual(written, len(payload))
                self.assertEqual(tail_hash, sha256(payload[512:]).hexdigest())
                self.assertEqual(os.pread(fd, len(payload), 512), payload)
            finally:
                os.close(fd)

    def test_range_writer_writes_zero_ranges_and_reports_payload_bytes(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source.img"
            source.write_bytes(b"\x11" * 1024 + bytes(1024) + b"\x22" * 1024)
            target = root / "target.img"
            target.write_bytes(b"\xa5" * 4096)
            fd = os.open(target, os.O_RDWR)
            try:
                written, hashes = PROVISION.write_file_ranges(
                    source, fd, 512, [(1024, 1024), (2048, 1024)]
                )
                self.assertEqual(written, 2048)
                self.assertEqual(os.pread(fd, 1024, 1536), bytes(1024))
                self.assertEqual(os.pread(fd, 1024, 2560), b"\x22" * 1024)
                PROVISION.verify_target_ranges(fd, hashes)
            finally:
                os.close(fd)

    def test_readback_clone_uses_actual_target_ranges(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            target = root / "target.img"
            target.write_bytes(b"\xa5" * 4096)
            fd = os.open(target, os.O_RDONLY)
            clone = root / "readback.img"
            try:
                digests = PROVISION.copy_actual_ranges(fd, 0, 4096, clone, [(512, 1024)])
                self.assertEqual(os.pread(fd, 1024, 512), clone.read_bytes()[512:1536])
                self.assertEqual(digests[0], sha256(b"\xa5" * 1024).hexdigest())
            finally:
                os.close(fd)

    def test_mcopy_verification_closes_both_pipe_handles(self):
        class Process:
            def __init__(self):
                self.stdout = BytesIO(b"synthetic fat file")
                self.stderr = BytesIO()

            def wait(self):
                return 0

        process = Process()
        with patch.object(PROVISION.subprocess, "Popen", return_value=process):
            digest = PROVISION.hash_fat_file(Path("unused.img"), "KERNEL", Path("unused.conf"))
        self.assertEqual(digest, sha256(b"synthetic fat file").hexdigest())
        self.assertTrue(process.stdout.closed)
        self.assertTrue(process.stderr.closed)

    def write_sd_sysfs(self, root, *, card_type="SD", name="TST01",
                       cid="035344545354303180a1b2c3d400ba01", serial="0xa1b2c3d4"):
        attributes = root / "class/block/mmcblk0/device"
        attributes.mkdir(parents=True)
        for attribute, value in (("type", card_type), ("name", name),
                                 ("cid", cid), ("serial", serial)):
            (attributes / attribute).write_text(value + "\n")

    def test_native_sd_rm_zero_requires_matching_sysfs_cid_identity(self):
        with TemporaryDirectory() as temporary:
            sysfs = Path(temporary)
            self.write_sd_sysfs(sysfs)
            identity = PROVISION.target_identity(
                Path("/dev/disk/by-id/mmc-TST01_0xa1b2c3d4"),
                Path("/dev/mmcblk0"),
                {"tran": "mmc", "rm": False, "serial": "0xa1b2c3d4", "wwn": None},
                sysfs_root=sysfs,
            )
            self.assertEqual(identity, "mmc-TST01_0xa1b2c3d4")

    def test_embedded_emmc_and_missing_cid_are_rejected(self):
        with TemporaryDirectory() as temporary:
            sysfs = Path(temporary)
            self.write_sd_sysfs(sysfs, card_type="MMC")
            args = (Path("/dev/disk/by-id/mmc-TST01_0xa1b2c3d4"), Path("/dev/mmcblk0"))
            inventory = {"tran": "mmc", "rm": False, "serial": "0xa1b2c3d4"}
            with self.assertRaisesRegex(ValueError, "embedded eMMC is rejected"):
                PROVISION.target_identity(*args, inventory, sysfs_root=sysfs)

            (sysfs / "class/block/mmcblk0/device/cid").unlink()
            with self.assertRaisesRegex(ValueError, "lacks readable SD hardware identity"):
                PROVISION.target_identity(*args, inventory, sysfs_root=sysfs)

    def test_native_sd_rejects_inconsistent_hardware_and_stable_identities(self):
        with TemporaryDirectory() as temporary:
            sysfs = Path(temporary)
            self.write_sd_sysfs(sysfs)
            path = Path("/dev/disk/by-id/mmc-TST01_0xa1b2c3d4")
            device = Path("/dev/mmcblk0")
            with self.assertRaisesRegex(ValueError, "serial identities do not match"):
                PROVISION.target_identity(
                    path, device,
                    {"tran": "mmc", "rm": False, "serial": "0x12345678"},
                    sysfs_root=sysfs,
                )
            with self.assertRaisesRegex(ValueError, "by-id path does not match"):
                PROVISION.target_identity(
                    Path("/dev/disk/by-id/mmc-TST01_0x12345678"), device,
                    {"tran": "mmc", "rm": False, "serial": "0xa1b2c3d4"},
                    sysfs_root=sysfs,
                )

    def test_existing_removable_usb_identity_behavior_is_preserved(self):
        identity = PROVISION.target_identity(
            Path("/dev/disk/by-id/usb-Reader_USB123"), Path("/dev/sdz"),
            {"tran": "usb", "rm": True, "serial": "USB123", "wwn": None},
        )
        self.assertEqual(identity, "USB123")
        with self.assertRaisesRegex(ValueError, "not reported as removable"):
            PROVISION.target_identity(
                Path("/dev/disk/by-id/usb-Reader_USB123"), Path("/dev/sdz"),
                {"tran": "usb", "rm": False, "serial": "USB123"},
            )

    def test_existing_signatures_require_explicit_overwrite_authorization(self):
        signatures = ("mmcblk0:dos", "mmcblk0p1:vfat", "mmcblk0p2:ext4")
        with self.assertRaisesRegex(ValueError, "explicit overwrite authorization"):
            PROVISION.validate_signature_policy(
                signatures, allow_existing_signatures=False
            )
        PROVISION.validate_signature_policy(
            signatures, allow_existing_signatures=True
        )
        PROVISION.validate_signature_policy((), allow_existing_signatures=False)

    def test_signature_inventory_includes_parent_and_each_partition(self):
        replies = iter(("dos\n", "vfat\n", "ext4\n", "exfat\n"))
        inventory = {"children": [
            {"path": "/dev/mmcblk0p1"}, {"path": "/dev/mmcblk0p2"},
            {"path": "/dev/mmcblk0p3"},
        ]}
        with patch.object(PROVISION.subprocess, "run", side_effect=lambda *args, **kwargs: type(
                "Result", (), {"returncode": 0, "stdout": next(replies)})()):
            signatures = PROVISION.recognized_signatures(
                Path("/dev/mmcblk0"), inventory
            )
        self.assertEqual(signatures, (
            "mmcblk0:dos", "mmcblk0p1:vfat", "mmcblk0p2:ext4", "mmcblk0p3:exfat"
        ))

    def test_native_mmc_flushes_buffers_without_usb_poweroff(self):
        with patch.object(PROVISION, "whole_disk_inventory", return_value={"tran": "mmc"}), \
                patch.object(PROVISION.subprocess, "run") as run:
            result = PROVISION.finish_safe_removal(Path("/dev/mmcblk0"))
        self.assertIn("native MMC buffers flushed", result)
        run.assert_called_once()
        self.assertEqual(run.call_args.args[0], ["blockdev", "--flushbufs", "/dev/mmcblk0"])

    def test_usb_removal_still_requires_udisks_poweroff_success(self):
        with patch.object(PROVISION, "whole_disk_inventory", return_value={"tran": "usb"}), \
                patch.object(PROVISION.subprocess, "run") as run:
            result = PROVISION.finish_safe_removal(Path("/dev/sdz"))
        self.assertEqual(result, "USB device power-off confirmed")
        self.assertEqual(run.call_args.args[0], [
            "udisksctl", "power-off", "--block-device", "/dev/sdz"
        ])
        with patch.object(PROVISION, "whole_disk_inventory", return_value={"tran": "usb"}), \
                patch.object(PROVISION.subprocess, "run", side_effect=PROVISION.subprocess.CalledProcessError(1, "udisksctl")):
            with self.assertRaises(PROVISION.subprocess.CalledProcessError):
                PROVISION.finish_safe_removal(Path("/dev/sdz"))

    def test_internal_nvme_is_not_a_removable_target(self):
        with self.assertRaisesRegex(ValueError, "not reported as removable"):
            PROVISION.target_identity(
                Path("/dev/disk/by-id/nvme-eui.001122"), Path("/dev/nvme0n1"),
                {"tran": "nvme", "rm": False, "serial": "001122"},
            )

    def test_virtual_disk_creation_rejects_insufficient_capacity(self):
        target = PROVISION.VIRTUAL_ROOT / "too-small-test.img"
        with self.assertRaisesRegex(ValueError, "at least"):
            PROVISION.create_virtual_disk(target, PROVISION.MIN_CARD_BYTES - 512)
        self.assertFalse(target.exists())

    def test_production_target_must_be_explicit_by_id_link(self):
        with self.assertRaisesRegex(ValueError, "by-id"):
            PROVISION.validate_removable_target(Path("/dev/nvme0n1"))
        with self.assertRaisesRegex(ValueError, "by-id"):
            PROVISION.validate_removable_target(Path("/dev/sda"))

    def test_refreshed_partition_inventory_compares_lsblk_byte_sizes(self):
        size = PROVISION.MIN_CARD_BYTES
        p3_sectors = size // PROVISION.SECTOR - PROVISION.P3_START
        inventory = {
            "size": size,
            "tran": "mmc",
            "rm": False,
            "serial": "0x237f9ad1",
            "children": [
                {"partn": 1, "start": PROVISION.P1_START,
                 "size": PROVISION.P1_SIZE * PROVISION.SECTOR,
                 "path": "/dev/mmcblk0p1", "mountpoints": []},
                {"partn": 2, "start": PROVISION.P2_START,
                 "size": PROVISION.P2_SIZE * PROVISION.SECTOR,
                 "path": "/dev/mmcblk0p2", "mountpoints": []},
                {"partn": 3, "start": PROVISION.P3_START,
                 "size": p3_sectors * PROVISION.SECTOR,
                 "path": "/dev/mmcblk0p3", "mountpoints": []},
            ],
            "mountpoints": [],
        }
        stable_path = Path("/dev/disk/by-id/mmc-SU08G_0x237f9ad1")
        device = Path("/dev/mmcblk0")
        with (
            patch.object(PROVISION.subprocess, "run",
                         return_value=PROVISION.subprocess.CompletedProcess([], 0)),
            patch.object(PROVISION, "whole_disk_inventory", return_value=inventory),
            patch.object(PROVISION, "target_identity", return_value="mmc-SU08G_0x237f9ad1"),
            patch.object(Path, "is_block_device", return_value=True),
        ):
            partitions = PROVISION.verify_refreshed_partitions(
                device, size, p3_sectors, stable_path, "mmc-SU08G_0x237f9ad1"
            )
        self.assertEqual(len(partitions), 3)
        self.assertEqual(partitions[0]["size"], PROVISION.P1_SIZE * PROVISION.SECTOR)
        self.assertEqual(partitions[2]["start"], PROVISION.P3_START)

    def test_interrupted_virtual_provisioning_retains_failure_record(self):
        with TemporaryDirectory(prefix="kiddos-compact-test-", dir=PROVISION.ROOT / "build") as name:
            root = Path(name)
            virtual_root = root / "compact-test"
            virtual_root.mkdir()
            (virtual_root / PROVISION.VIRTUAL_MARKER).write_text(json.dumps({
                "version": 1,
                "purpose": "KiddOS compact provisioning virtual tests",
            }))
            target = virtual_root / "interrupted.img"
            with target.open("xb") as stream:
                stream.truncate(PROVISION.MIN_CARD_BYTES)

            scratch_root = root / "kiddos-scratch"
            manifest = {
                "host_write_estimate": {"base_total_bytes": 1},
                "components": {
                    "compact_os": {"bytes": 1, "sha256": "0" * 64},
                    "games_template": {"bytes": 1, "sha256": "0" * 64},
                },
            }
            scratch_factory = lambda label, reserve_bytes: artifact_policy.BuildScratch(
                label, root=scratch_root, reserve_bytes=0
            )
            with (
                patch.object(PROVISION, "ROOT", root),
                patch.object(PROVISION, "VIRTUAL_ROOT", virtual_root),
                patch.object(PROVISION, "verify_bundle", return_value=manifest),
                patch.object(PROVISION, "preflight", return_value={}),
                patch.object(PROVISION, "BuildScratch", side_effect=scratch_factory),
                patch.object(PROVISION, "write_gzip_component", side_effect=KeyboardInterrupt("power loss")),
            ):
                with self.assertRaisesRegex(KeyboardInterrupt, "power loss"):
                    PROVISION.provision(
                        target,
                        root,
                        virtual=True,
                        confirmation=f"VIRTUAL TEST {target.name}",
                        apply=True,
                    )

            failed = list(scratch_root.glob("failed-*-compact-provision-*"))
            self.assertEqual(len(failed), 1)
            self.assertIn("KeyboardInterrupt", (failed[0] / "provision.log").read_text())
            marker = json.loads((failed[0] / ".kiddos-scratch.json").read_text())
            self.assertEqual(marker["state"], "failed")

    @unittest.skipUnless(os.environ.get("KIDDOS_RUN_COMPACT_VIRTUAL_TESTS") == "1",
                         "set KIDDOS_RUN_COMPACT_VIRTUAL_TESTS=1 for the prefilled 8/16/32/64 GB matrix")
    def test_prefilled_reused_virtual_cards_at_all_supported_capacities(self):
        artifacts = Path(os.environ.get(
            "KIDDOS_COMPACT_ARTIFACTS",
            PROVISION.ROOT / "build/compact-release/20261208-candidate-v2",
        ))
        if not (artifacts / "manifest.json").is_file():
            self.skipTest("compact artifact bundle is unavailable")
        sizes = (PROVISION.MIN_CARD_BYTES, 16_000_000_000, 32_000_000_000, 64_000_000_000)
        fill = b"\xa5" * (4 * PROVISION.CHUNK)
        tail_marker = b"\x5a" * PROVISION.SECTOR
        for size in sizes:
            target = PROVISION.VIRTUAL_ROOT / f"reused-{size}-test.img"
            try:
                PROVISION.create_virtual_disk(target, size)
                with target.open("r+b", buffering=0) as stream:
                    remaining = PROVISION.MIN_CARD_BYTES
                    while remaining:
                        block = fill[:min(len(fill), remaining)]
                        stream.write(block)
                        remaining -= len(block)
                    stream.seek(size - PROVISION.SECTOR)
                    stream.write(tail_marker)
                    stream.flush()
                    os.fsync(stream.fileno())
                with redirect_stdout(StringIO()):
                    result = PROVISION.provision(
                        target, artifacts, virtual=True,
                        confirmation=f"VIRTUAL TEST {target.name}", apply=True,
                    )
                self.assertEqual(result["status"], "verified")
                self.assertGreater(result["total_host_write_bytes"], result["compact_os_host_write_bytes"])
                self.assertLess(result["games_required_ranges_host_write_bytes"],
                                size - PROVISION.P3_START * PROVISION.SECTOR)
                self.assertEqual(result["safe_removal"], "not-applicable-virtual")
                with target.open("rb", buffering=0) as stream:
                    stream.seek(size - PROVISION.SECTOR)
                    self.assertEqual(stream.read(PROVISION.SECTOR), tail_marker)
                self.assertEqual(result["filesystem_check"],
                                 "clean (read-back contents; unused GAMES clusters excluded)")
            finally:
                target.unlink(missing_ok=True)


if __name__ == "__main__":
    unittest.main()
