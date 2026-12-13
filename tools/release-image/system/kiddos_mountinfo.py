"""Small read-only helpers for validating systemd mount identities."""

from __future__ import annotations

import os
from pathlib import Path
import stat
import uuid as uuidlib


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
            "device_number": left[2],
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


def mounted_ext4_source_matches_uuid(
    mounted: dict[str, str],
    uuid: str,
    *,
    stat_fn=os.stat,
    open_fn=os.open,
    fstat_fn=os.fstat,
    pread_fn=os.pread,
    close_fn=os.close,
) -> bool:
    """Read the UUID from the mounted ext4 block source itself.

    This avoids the asynchronous /dev/disk/by-uuid link. The mountinfo major:
    minor pair is checked against the actual block node before its ext4
    superblock is read.
    """
    source = mounted.get("source", "")
    device_number = mounted.get("device_number", "")
    try:
        wanted_uuid = uuidlib.UUID(uuid).bytes
        major_text, minor_text = device_number.split(":", 1)
        expected_device = (int(major_text), int(minor_text))
        info = stat_fn(source)
        if not stat.S_ISBLK(info.st_mode):
            return False
        actual_device = (os.major(info.st_rdev), os.minor(info.st_rdev))
        if actual_device != expected_device:
            return False
        descriptor = open_fn(source, os.O_RDONLY | os.O_CLOEXEC | os.O_NOFOLLOW)
    except (OSError, ValueError, TypeError):
        return False

    try:
        opened = fstat_fn(descriptor)
        if not stat.S_ISBLK(opened.st_mode):
            return False
        if (os.major(opened.st_rdev), os.minor(opened.st_rdev)) != expected_device:
            return False
        magic = pread_fn(descriptor, 2, 1024 + 0x38)
        actual_uuid = pread_fn(descriptor, 16, 1024 + 0x68)
        return magic == b"\x53\xef" and actual_uuid == wanted_uuid
    except OSError:
        return False
    finally:
        close_fn(descriptor)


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
