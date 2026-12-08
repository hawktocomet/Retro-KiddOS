#!/usr/bin/env python3
"""Repair only checksum-verified, release-owned KiddOS runtime files."""

from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import sys
import tempfile


LIVE_ROOT = Path(os.environ.get("KIDDOS_RUNTIME_ROOT", "/storage/roms"))
PACKAGE_ROOT = Path(os.environ.get(
    "KIDDOS_RUNTIME_PACKAGE", "/usr/share/kiddos-release/runtime/roms"
))
MANIFEST = Path(os.environ.get(
    "KIDDOS_RUNTIME_MANIFEST",
    "/usr/share/kiddos-release/runtime/runtime-inventory.json",
))
DIAGNOSTICS = Path(os.environ.get(
    "KIDDOS_BOOT_DIAGNOSTICS", "/usr/libexec/kiddos-boot-diagnostics"
))


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def safe_relative(value: str) -> PurePosixPath:
    relative = PurePosixPath(value)
    if relative.is_absolute() or not relative.parts or ".." in relative.parts:
        raise ValueError(f"unsafe runtime inventory path: {value!r}")
    if any(part in {"", "."} for part in relative.parts):
        raise ValueError(f"unsafe runtime inventory path: {value!r}")
    return relative


def no_symlink_path(root: Path, relative: PurePosixPath) -> Path:
    current = root
    for part in relative.parts:
        current = current / part
        if current.is_symlink():
            raise ValueError(f"runtime path contains a symlink: {current}")
    return current


def matches(path: Path, entry: dict) -> bool:
    try:
        info = path.lstat()
        return (
            path.is_file()
            and not path.is_symlink()
            and info.st_size == entry["size"]
            and sha256(path) == entry["sha256"]
        )
    except (OSError, KeyError, TypeError):
        return False


def event(message: str) -> None:
    try:
        import subprocess
        subprocess.run(
            [str(DIAGNOSTICS), "event", message],
            check=False,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            timeout=2,
        )
    except (OSError, subprocess.TimeoutExpired):
        pass


def repair(entry: dict) -> None:
    relative = safe_relative(entry["path"])
    source = no_symlink_path(PACKAGE_ROOT, relative)
    target = no_symlink_path(LIVE_ROOT, relative)
    if not matches(source, entry):
        raise ValueError(f"packaged runtime checksum mismatch: {relative}")
    if matches(target, entry):
        return

    target.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=".kiddos-runtime-", dir=target.parent
    )
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as output, source.open("rb") as input_stream:
            shutil.copyfileobj(input_stream, output, 1024 * 1024)
            output.flush()
            os.fsync(output.fileno())
        os.chmod(temporary, entry["mode"])
        os.replace(temporary, target)
        if not matches(target, entry):
            raise OSError(f"runtime repair did not validate: {relative}")
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass


def main() -> int:
    try:
        document = json.loads(MANIFEST.read_text(encoding="utf-8"))
        entries = document["files"]
        if document.get("version") != 1 or not entries:
            raise ValueError("unsupported or empty runtime inventory")
        seen = set()
        for entry in entries:
            path = entry["path"]
            if path in seen:
                raise ValueError(f"duplicate runtime inventory path: {path}")
            seen.add(path)
            safe_relative(path)
            if len(entry["sha256"]) != 64 or entry["size"] < 0:
                raise ValueError(f"invalid runtime inventory record: {path}")

        recovered = 0
        for entry in entries:
            relative = safe_relative(entry["path"])
            target = no_symlink_path(LIVE_ROOT, relative)
            if not matches(target, entry):
                repair(entry)
                recovered += 1
        event(f"runtime-integrity result=verified recovered={recovered}")
        print(f"verified {len(entries)} runtime files; recovered {recovered}")
        return 0
    except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError) as error:
        event(f"runtime-integrity result=failed error={type(error).__name__}")
        print(f"runtime integrity failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
