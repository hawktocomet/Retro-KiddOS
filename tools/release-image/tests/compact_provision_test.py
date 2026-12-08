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
