import importlib.util
import json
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
            PROVISION.validate_blank_removable(Path("/dev/nvme0n1"))
        with self.assertRaisesRegex(ValueError, "by-id"):
            PROVISION.validate_blank_removable(Path("/dev/sda"))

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
                patch.object(PROVISION, "write_gzip_sparse", side_effect=KeyboardInterrupt("power loss")),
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


if __name__ == "__main__":
    unittest.main()
