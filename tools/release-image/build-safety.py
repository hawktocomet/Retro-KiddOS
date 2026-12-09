#!/usr/bin/env python3
"""Resource preflight and narrowly scoped scratch lifecycle for image builds."""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

MARKER = ".kiddos-release-image-scratch.json"
SCRATCH_PREFIX = "run-"
MIB = 1024 * 1024
GIB = 1024 * MIB


def filesystem_type(path: Path) -> str:
    result = subprocess.run(
        ["findmnt", "-n", "-o", "FSTYPE", "-T", str(path)],
        check=True,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    return result.stdout.strip()


def available_bytes(path: Path) -> int:
    stats = os.statvfs(path)
    return stats.f_bavail * stats.f_frsize


def mem_available_bytes(meminfo: Path = Path("/proc/meminfo")) -> int:
    for line in meminfo.read_text().splitlines():
        if line.startswith("MemAvailable:"):
            return int(line.split()[1]) * 1024
    raise RuntimeError("MemAvailable is unavailable from /proc/meminfo")


def check_resources(paths: list[Path], min_free: int, min_memory: int,
                    memory_available: int | None = None,
                    fs_types: dict[str, str] | None = None,
                    free_by_path: dict[str, int] | None = None) -> list[str]:
    failures: list[str] = []
    print("Resource preflight (no image data has been written):")
    for path in paths:
        resolved = path.resolve(strict=True)
        fs_type = (fs_types[str(path)] if fs_types and str(path) in fs_types
                   else filesystem_type(resolved))
        if fs_type in {"tmpfs", "ramfs"}:
            failures.append(f"{path} is on {fs_type}; build storage must be disk-backed")
        device = resolved.stat().st_dev
        free = (free_by_path or {}).get(str(path), available_bytes(resolved))
        print(f"  {path}: filesystem={fs_type}, device={device}, available={free / GIB:.1f} GiB")
        if free < min_free:
            failures.append(
                f"{path} has {free / GIB:.1f} GiB available; "
                f"requires at least {min_free / GIB:.1f} GiB"
            )
    memory = memory_available if memory_available is not None else mem_available_bytes()
    print(f"  memory available: {memory / GIB:.1f} GiB")
    print("  SquashFS limits: at most 2 workers; mksquashfs cache 2 GiB; "
          "unsquashfs cache 1 GiB")
    if memory < min_memory:
        failures.append(
            f"only {memory / GIB:.1f} GiB memory available; "
            f"requires at least {min_memory / GIB:.1f} GiB"
        )
    return failures


def safe_root(root: Path) -> Path:
    if root.is_symlink():
        raise RuntimeError(f"scratch root must not be a symlink: {root}")
    root.mkdir(parents=True, exist_ok=True)
    resolved = root.resolve(strict=True)
    if not resolved.is_dir():
        raise RuntimeError(f"scratch root is not a directory: {root}")
    return resolved


def owned_scratch(path: Path, root: Path) -> tuple[Path, dict]:
    root_real = safe_root(root)
    if path.is_symlink():
        raise RuntimeError(f"refusing symlink scratch path: {path}")
    candidate = path.absolute()
    if candidate.parent.resolve(strict=True) != root_real or not candidate.name.startswith(SCRATCH_PREFIX):
        raise RuntimeError(f"scratch path is not a direct generated child of {root_real}: {candidate}")
    marker_path = candidate / MARKER
    if not candidate.is_dir() or marker_path.is_symlink() or not marker_path.is_file():
        raise RuntimeError(f"missing generated scratch marker: {candidate}")
    try:
        marker = json.loads(marker_path.read_text())
    except (OSError, json.JSONDecodeError) as exc:
        raise RuntimeError(f"invalid scratch marker in {candidate}: {exc}") from exc
    if marker.get("schema") != 1 or marker.get("run_id") != candidate.name:
        raise RuntimeError(f"scratch marker does not match directory: {candidate}")
    return candidate, marker


def prune_failed(root: Path, keep: int) -> list[Path]:
    root_real = safe_root(root)
    failures: list[tuple[float, Path]] = []
    for child in root_real.iterdir():
        if child.is_symlink() or not child.is_dir() or not child.name.startswith(SCRATCH_PREFIX):
            continue
        try:
            candidate, marker = owned_scratch(child, root_real)
        except RuntimeError:
            continue
        if marker.get("state") == "failed":
            failures.append((candidate.stat().st_mtime, candidate))
    failures.sort(reverse=True)
    removed: list[Path] = []
    for _, candidate in failures[keep:]:
        # Revalidate immediately before removal. Only this tool's marked failed
        # per-run directories are candidates; output directories are elsewhere.
        _, marker = owned_scratch(candidate, root_real)
        if marker.get("state") != "failed":
            continue
        shutil.rmtree(candidate)
        removed.append(candidate)
    return removed


def command_create(args: argparse.Namespace) -> None:
    root = safe_root(Path(args.root))
    run_id = args.run_id
    if not run_id.startswith(SCRATCH_PREFIX) or "/" in run_id or run_id in {".", ".."}:
        raise RuntimeError("invalid generated run id")
    candidate = root / run_id
    candidate.mkdir(mode=0o700)
    marker = {"schema": 1, "run_id": run_id, "state": "running"}
    (candidate / MARKER).write_text(json.dumps(marker) + "\n")
    os.chmod(candidate / MARKER, 0o600)
    print(candidate)


def command_recover(args: argparse.Namespace) -> None:
    """Mark interrupted runs failed after the caller acquired the build lock."""
    if args.keep < 0:
        raise RuntimeError("failed scratch retention cannot be negative")
    root = safe_root(Path(args.root))
    recovered: list[Path] = []
    for child in root.iterdir():
        if child.is_symlink() or not child.is_dir() or not child.name.startswith(SCRATCH_PREFIX):
            continue
        try:
            candidate, marker = owned_scratch(child, root)
        except RuntimeError:
            continue
        if marker.get("state") != "running":
            continue
        marker["state"] = "failed"
        (candidate / MARKER).write_text(json.dumps(marker) + "\n")
        os.chmod(candidate / MARKER, 0o600)
        recovered.append(candidate)
    for candidate in recovered:
        print(f"Marked interrupted generated scratch as failed: {candidate}")
    for candidate in prune_failed(root, args.keep):
        print(f"Removed older failed generated scratch: {candidate}")


def command_finish(args: argparse.Namespace) -> None:
    if args.keep < 0:
        raise RuntimeError("failed scratch retention cannot be negative")
    root = Path(args.root)
    candidate, marker = owned_scratch(Path(args.path), root)
    if args.state == "recovered":
        if marker.get("state") != "failed":
            raise RuntimeError(f"only failed scratch can be marked recovered: {candidate}")
        marker["state"] = "recovered"
        (candidate / MARKER).write_text(json.dumps(marker) + "\n")
        os.chmod(candidate / MARKER, 0o600)
        print(f"Preserved recovered generated scratch: {candidate}")
        return
    if marker.get("state") != "running":
        raise RuntimeError(f"scratch is not an active build: {candidate}")
    if args.state == "success":
        shutil.rmtree(candidate)
        print(f"Removed successful generated scratch: {candidate}")
        return
    marker["state"] = "failed"
    (candidate / MARKER).write_text(json.dumps(marker) + "\n")
    os.chmod(candidate / MARKER, 0o600)
    print(f"Preserved failed generated scratch: {candidate}")
    for removed in prune_failed(root, args.keep):
        print(f"Removed older failed generated scratch: {removed}")


def main() -> int:
    parser = argparse.ArgumentParser()
    subparsers = parser.add_subparsers(dest="command", required=True)

    preflight = subparsers.add_parser("preflight")
    preflight.add_argument("--path", action="append", type=Path, required=True)
    preflight.add_argument("--minimum-free-gib", type=float, default=20.0)
    preflight.add_argument("--minimum-memory-gib", type=float, default=6.0)
    preflight.set_defaults(func=lambda args: _preflight(args))

    create = subparsers.add_parser("create")
    create.add_argument("--root", required=True, type=Path)
    create.add_argument("--run-id", required=True)
    create.set_defaults(func=command_create)

    recover = subparsers.add_parser("recover")
    recover.add_argument("--root", required=True, type=Path)
    recover.add_argument("--keep", type=int, default=3)
    recover.set_defaults(func=command_recover)

    finish = subparsers.add_parser("finish")
    finish.add_argument("--root", required=True, type=Path)
    finish.add_argument("--path", required=True, type=Path)
    finish.add_argument("--state", choices=("success", "failed", "recovered"), required=True)
    finish.add_argument("--keep", type=int, default=3)
    finish.set_defaults(func=command_finish)

    args = parser.parse_args()
    try:
        args.func(args)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"build safety error: {exc}", file=sys.stderr)
        return 2
    return 0


def _preflight(args: argparse.Namespace) -> None:
    min_free = int(args.minimum_free_gib * GIB)
    min_memory = int(args.minimum_memory_gib * GIB)
    failures = check_resources(args.path, min_free, min_memory)
    if failures:
        for failure in failures:
            print(f"ERROR: {failure}", file=sys.stderr)
        raise RuntimeError("resource preflight failed")
    print("PASS: disk-backed storage and minimum resource headroom available")


if __name__ == "__main__":
    raise SystemExit(main())
