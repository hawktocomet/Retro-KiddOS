import importlib.util
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from uuid import uuid4

SCRIPT = Path(__file__).resolve().parents[1] / "artifact_policy.py"
SPEC = importlib.util.spec_from_file_location("kiddos_artifact_policy", SCRIPT)
assert SPEC and SPEC.loader
POLICY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(POLICY)


class ArtifactPolicyTests(unittest.TestCase):
    def test_success_cleans_only_owned_work_and_preserves_release_output(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            scratch_root = root / "build/kiddos-scratch"
            accepted = root / "build/factory-release/accepted"
            accepted.mkdir(parents=True)
            marker = accepted / "manifest.txt"
            marker.write_text("retain")

            scratch = POLICY.BuildScratch("compact-build", root=scratch_root, reserve_bytes=0)
            (scratch.path / "temporary.img").write_bytes(b"generated")
            work_path = scratch.path
            scratch.succeed()

            self.assertFalse(work_path.exists())
            self.assertEqual(marker.read_text(), "retain")

    def test_failed_scratch_is_archived_and_pruning_is_dry_run_by_default(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary) / "build/kiddos-scratch"
            root.mkdir(parents=True)
            created = []
            for index in range(4):
                path = root / f"failed-20261208-00000{index}-probe-{uuid4().hex}"
                path.mkdir()
                (path / ".kiddos-scratch.json").write_text(json.dumps({
                    "version": 1, "id": uuid4().hex, "state": "failed",
                    "updated_utc": index,
                }))
                (path / "build.log").write_text(f"failure {index}")
                created.append(path)

            planned = POLICY.prune_failed(root, keep=2, apply=False)
            self.assertEqual(len(planned), 2)
            self.assertTrue(all(path.exists() for path in created))

            removed = POLICY.prune_failed(root, keep=2, apply=True)
            self.assertEqual(set(removed), set(planned))
            self.assertTrue(all(not path.exists() for path in removed))
            self.assertEqual(len(POLICY.inventory(root)), 2)

    def test_unmarked_or_symlinked_candidates_are_never_pruned(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary) / "scratch"
            root.mkdir()
            unmarked = root / "failed-unmarked"
            unmarked.mkdir()
            (unmarked / "build.log").write_text("keep")
            outside = Path(temporary) / "outside"
            outside.mkdir()
            (outside / ".kiddos-scratch.json").write_text(json.dumps({
                "version": 1, "id": uuid4().hex, "state": "failed", "updated_utc": 0,
            }))
            link = root / "failed-linked"
            link.symlink_to(outside, target_is_directory=True)

            self.assertEqual(POLICY.prune_failed(root, keep=1, apply=True), [])
            self.assertTrue(unmarked.exists())
            self.assertTrue((outside / ".kiddos-scratch.json").exists())

    def test_preflight_rejects_less_than_the_reserved_free_space(self):
        with TemporaryDirectory() as temporary:
            with self.assertRaisesRegex(OSError, "Build preflight needs"):
                POLICY.preflight(Path(temporary), reserve_bytes=10**15)


if __name__ == "__main__":
    unittest.main()
