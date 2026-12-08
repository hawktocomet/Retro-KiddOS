"""Bounded SSD-backed scratch lifecycle for KiddOS host builds."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import time
from uuid import uuid4

ROOT = Path(__file__).resolve().parents[2]
SCRATCH_ROOT = ROOT / "build/kiddos-scratch"
MIN_AVAILABLE_BYTES = 15 * 1024**3
FAILED_RETENTION = 5


def memory_snapshot() -> dict[str, int | None]:
    values: dict[str, int | None] = {"available_bytes": None, "swap_free_bytes": None}
    try:
        for line in Path("/proc/meminfo").read_text().splitlines():
            name, _, rest = line.partition(":")
            amount = int(rest.strip().split()[0]) * 1024
            if name == "MemAvailable":
                values["available_bytes"] = amount
            elif name == "SwapFree":
                values["swap_free_bytes"] = amount
    except (OSError, ValueError, IndexError):
        pass
    return values


def preflight(path: Path = ROOT, reserve_bytes: int = MIN_AVAILABLE_BYTES) -> dict:
    disk = shutil.disk_usage(path)
    if disk.free < reserve_bytes:
        raise OSError(
            f"Build preflight needs {reserve_bytes:,} bytes free; only {disk.free:,} are available"
        )
    return {"available_disk_bytes": disk.free, **memory_snapshot()}


class BuildScratch:
    def __init__(self, label: str, *, root: Path = SCRATCH_ROOT,
                 reserve_bytes: int = MIN_AVAILABLE_BYTES):
        if not label or any(character not in "abcdefghijklmnopqrstuvwxyz0123456789-" for character in label):
            raise ValueError("Scratch labels may contain lowercase ASCII letters, numbers, and hyphens")
        self.root = Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True)
        preflight(self.root.parent, reserve_bytes)
        stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime())
        self.identifier = uuid4().hex
        self.path = self.root / f"working-{stamp}-{label}-{self.identifier}"
        self.path.mkdir(mode=0o700)
        self._write_marker("working")

    def _write_marker(self, state: str, error: str | None = None):
        payload = {"version": 1, "id": self.identifier, "state": state,
                   "label": self.path.name, "updated_utc": int(time.time())}
        if error:
            payload["error"] = error[:1000]
        (self.path / ".kiddos-scratch.json").write_text(
            json.dumps(payload, sort_keys=True, indent=2) + "\n", encoding="utf-8"
        )

    def owns(self, path: Path) -> bool:
        try:
            resolved = path.resolve(strict=True)
            if resolved.parent != self.root or not resolved.name.startswith("working-"):
                return False
            marker = json.loads((resolved / ".kiddos-scratch.json").read_text(encoding="utf-8"))
            return marker.get("id") == self.identifier and marker.get("state") == "working"
        except (OSError, ValueError, TypeError):
            return False

    def succeed(self):
        if not self.owns(self.path):
            raise ValueError("Refusing to clean a scratch directory without its ownership marker")
        shutil.rmtree(self.path)

    def fail(self, error: BaseException | str):
        if not self.owns(self.path):
            raise ValueError("Refusing to archive a scratch directory without its ownership marker")
        self._write_marker("failed", str(error))
        failed = self.root / self.path.name.replace("working-", "failed-", 1)
        self.path.rename(failed)
        prune_failed(self.root, keep=FAILED_RETENTION, apply=True)
        return failed


def inventory(root: Path = SCRATCH_ROOT) -> list[dict]:
    root = Path(root).resolve()
    if not root.exists():
        return []
    result = []
    for path in sorted(root.iterdir()):
        if path.is_symlink() or not path.is_dir() or not path.name.startswith(("working-", "failed-")):
            continue
        try:
            marker = json.loads((path / ".kiddos-scratch.json").read_text(encoding="utf-8"))
        except (OSError, ValueError):
            marker = {"state": "unmarked"}
        result.append({"path": str(path), "state": marker.get("state"),
                       "updated_utc": marker.get("updated_utc"),
                       "allocated_bytes": sum(
                           item.stat(follow_symlinks=False).st_blocks * 512
                           for item in path.rglob("*") if item.is_file() and not item.is_symlink()
                       )})
    return result


def prune_failed(root: Path = SCRATCH_ROOT, *, keep: int = FAILED_RETENTION,
                 apply: bool = False) -> list[Path]:
    root = Path(root).resolve()
    if keep < 1:
        raise ValueError("At least one failed build must be retained")
    candidates = []
    if not root.exists():
        return []
    for path in root.iterdir():
        if path.is_symlink() or not path.is_dir() or not path.name.startswith("failed-"):
            continue
        try:
            marker = json.loads((path / ".kiddos-scratch.json").read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        if marker.get("version") == 1 and marker.get("state") == "failed" and marker.get("id"):
            candidates.append((int(marker.get("updated_utc", 0)), path))
    candidates.sort(reverse=True)
    selected = [path for _, path in candidates[keep:]]
    if apply:
        for path in selected:
            marker = json.loads((path / ".kiddos-scratch.json").read_text(encoding="utf-8"))
            if (path.resolve(strict=True).parent != root
                    or marker.get("state") != "failed" or not marker.get("id")):
                raise ValueError(f"Scratch ownership changed during cleanup: {path}")
            shutil.rmtree(path)
    return selected


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=SCRATCH_ROOT)
    parser.add_argument("--keep-failed", type=int, default=FAILED_RETENTION)
    parser.add_argument("--apply", action="store_true", help="delete failed scratch entries beyond retention")
    args = parser.parse_args()
    print(json.dumps(inventory(args.root), sort_keys=True, indent=2))
    candidates = prune_failed(args.root, keep=args.keep_failed, apply=args.apply)
    print(("Removed" if args.apply else "Would remove") + f" {len(candidates)} old failed scratch directories:")
    for path in candidates:
        print(path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
