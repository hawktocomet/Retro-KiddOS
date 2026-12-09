"""Small read-only helpers for validating systemd mount identities."""

from __future__ import annotations

import os
from pathlib import Path


MOUNTINFO = Path(os.environ.get(
    "KIDDOS_MOUNTINFO_PATH", "/proc/self/mountinfo"
))
DEVICE_UUID_DIR = Path(os.environ.get(
    "KIDDOS_DEVICE_UUID_DIR", "/dev/disk/by-uuid"
))


def decode_mount_field(value: str) -> str:
    """Decode the four escaped characters used by proc mountinfo."""
    return (value.replace("\\040", " ")
            .replace("\\011", "\t")
            .replace("\\012", "\n")
            .replace("\\134", "\\"))


def mounts(path: Path = MOUNTINFO) -> list[dict[str, str]]:
    """Read mount points without depending on findmnt or other utilities."""
    result: list[dict[str, str]] = []
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return result

    for line in lines:
        before, separator, after = line.partition(" - ")
        if not separator:
            continue
        left = before.split()
        right = after.split()
        if len(left) < 5 or len(right) < 2:
            continue
        result.append({
            "target": decode_mount_field(left[4]),
            "fstype": right[0],
            "source": decode_mount_field(right[1]),
        })
    return result


def find_mount(target: str | Path, path: Path = MOUNTINFO) -> dict[str, str] | None:
    expected = str(target)
    match = None
    for entry in mounts(path):
        if entry["target"] == expected:
            # Later entries in mountinfo represent any mount layered over an
            # earlier mount at the same path.
            match = entry
    return match


def source_matches_uuid(
    source: str,
    uuid: str,
    uuid_dir: Path = DEVICE_UUID_DIR,
) -> bool:
    """Match a mounted block source to a known UUID symlink without probing it."""
    if source == f"UUID={uuid}":
        return True
    try:
        actual = Path(source).resolve(strict=True)
        expected = (uuid_dir / uuid).resolve(strict=True)
    except OSError:
        return False
    return actual == expected


def is_expected_mount(
    target: str | Path,
    fstype: str,
    uuid: str,
    path: Path = MOUNTINFO,
    uuid_dir: Path = DEVICE_UUID_DIR,
) -> bool:
    entry = find_mount(target, path)
    return bool(
        entry
        and entry["fstype"] == fstype
        and source_matches_uuid(entry["source"], uuid, uuid_dir)
    )


def describe_mount(target: str | Path, path: Path = MOUNTINFO) -> str:
    entry = find_mount(target, path)
    if not entry:
        return "unmounted"
    return f"{entry['source']} {entry['fstype']}"
