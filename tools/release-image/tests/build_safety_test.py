#!/usr/bin/env python3
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest
from argparse import Namespace
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import importlib.util

spec = importlib.util.spec_from_file_location(
    "build_safety", Path(__file__).resolve().parents[1] / "build-safety.py")
build_safety = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build_safety)


class BuildSafetyTests(unittest.TestCase):
    def test_preflight_accepts_disk_headroom_and_reports_limits(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                failures = build_safety.check_resources(
                    [path], 100, 100,
                    memory_available=200,
                    fs_types={str(path): "btrfs"},
                    free_by_path={str(path): 200})
            self.assertEqual(failures, [])
            self.assertIn("at most 2 workers", output.getvalue())

    def test_preflight_rejects_tmpfs_low_disk_and_low_memory(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            failures = build_safety.check_resources(
                [path], 300, 300,
                memory_available=100,
                fs_types={str(path): "tmpfs"},
                free_by_path={str(path): 200})
            joined = " ".join(failures)
            self.assertIn("tmpfs", joined)
            self.assertIn("requires at least", joined)
            self.assertIn("memory available", joined)

    def test_preflight_checks_and_reports_every_path_even_on_same_device(self):
        with tempfile.TemporaryDirectory() as temp:
            first = Path(temp) / "first"
            second = Path(temp) / "second"
            first.mkdir()
            second.mkdir()
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                failures = build_safety.check_resources(
                    [first, second], 100, 100,
                    memory_available=200,
                    fs_types={str(first): "btrfs", str(second): "btrfs"},
                    free_by_path={str(first): 200, str(second): 50})
            self.assertEqual(len(failures), 1)
            self.assertIn(str(second), failures[0])
            self.assertIn(str(first), output.getvalue())
            self.assertIn(str(second), output.getvalue())

    def test_success_cleanup_removes_only_marked_run(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "scratch"
            run_id = "run-success"
            with contextlib.redirect_stdout(io.StringIO()):
                build_safety.command_create(Namespace(root=root, run_id=run_id))
            run = root / run_id
            (run / "work").mkdir()
            (run / "work" / "generated.bin").write_bytes(b"disposable")
            preserved = root / "operator-notes"
            preserved.mkdir()
            (preserved / "keep.txt").write_text("keep")
            with contextlib.redirect_stdout(io.StringIO()):
                build_safety.command_finish(Namespace(
                    root=root, path=run, state="success", keep=3))
            self.assertFalse(run.exists())
            self.assertEqual((preserved / "keep.txt").read_text(), "keep")

    def test_failed_retention_is_bounded_and_ignores_unmarked_paths(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "scratch"
            root.mkdir()
            for index in range(4):
                run_id = f"run-{index}"
                run = root / run_id
                run.mkdir()
                (run / build_safety.MARKER).write_text(json.dumps({
                    "schema": 1, "run_id": run_id, "state": "failed"}))
                (run / "generated.bin").write_bytes(b"scratch")
                os.utime(run, (index + 1, index + 1))
            unmarked = root / "run-operator-data"
            unmarked.mkdir()
            (unmarked / "keep.txt").write_text("keep")
            removed = build_safety.prune_failed(root, keep=3)
            self.assertEqual([path.name for path in removed], ["run-0"])
            self.assertFalse((root / "run-0").exists())
            self.assertTrue(unmarked.exists())
            self.assertEqual(len([p for p in root.iterdir()
                                 if p.is_dir() and (p / build_safety.MARKER).exists()]), 3)

    def test_recovered_build_scratch_is_preserved_from_failed_pruning(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "scratch"
            with contextlib.redirect_stdout(io.StringIO()):
                build_safety.command_create(Namespace(root=root, run_id="run-recovered"))
            run = root / "run-recovered"
            (run / "work").mkdir()
            (run / "work" / "assembled.img").write_bytes(b"keep for evidence")
            with contextlib.redirect_stdout(io.StringIO()):
                build_safety.command_finish(Namespace(
                    root=root, path=run, state="failed", keep=3))
                build_safety.command_finish(Namespace(
                    root=root, path=run, state="recovered", keep=3))
            marker = json.loads((run / build_safety.MARKER).read_text())
            self.assertEqual(marker["state"], "recovered")
            self.assertEqual(
                build_safety.prune_failed(root, keep=0), [])
            self.assertTrue((run / "work/assembled.img").is_file())

    def test_recovery_marks_interrupted_runs_failed_and_bounds_retention(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "scratch"
            for index in range(4):
                with contextlib.redirect_stdout(io.StringIO()):
                    build_safety.command_create(Namespace(
                        root=root, run_id=f"run-interrupted-{index}"))
            unmarked = root / "operator-data"
            unmarked.mkdir()
            (unmarked / "keep.txt").write_text("keep")

            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                build_safety.command_recover(Namespace(root=root, keep=3))

            marked = [path for path in root.iterdir()
                      if path.is_dir() and (path / build_safety.MARKER).is_file()]
            self.assertEqual(len(marked), 3)
            for path in marked:
                self.assertEqual(json.loads(
                    (path / build_safety.MARKER).read_text())["state"], "failed")
            self.assertIn("Marked interrupted generated scratch as failed", output.getvalue())
            self.assertTrue(unmarked.exists())
            self.assertEqual((unmarked / "keep.txt").read_text(), "keep")


if __name__ == "__main__":
    unittest.main()
