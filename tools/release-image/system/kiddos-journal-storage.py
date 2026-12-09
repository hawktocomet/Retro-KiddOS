#!/usr/bin/env python3
"""Use STORAGE for persistent journald data when the prebuilt volume exists."""

from __future__ import annotations

import os
from pathlib import Path
import sys

from kiddos_mountinfo import find_mount, mounted_ext4_source_matches_uuid


def main() -> int:
    storage = Path(os.environ.get("KIDDOS_JOURNAL_STORAGE", "/storage"))
    expected_uuid = os.environ.get(
        "KIDDOS_JOURNAL_STORAGE_UUID", "66a1cba6-bd6c-4d85-8545-c508246ae2ee"
    )
    mounted = find_mount(storage)
    if mounted is None:
        print(f"persistent journal unavailable: {storage} is not mounted", file=sys.stderr)
        return 1
    if mounted["fstype"] != "ext4":
        print(
            f"persistent journal unavailable: {storage} uses "
            f"{mounted['fstype']}, expected ext4",
            file=sys.stderr,
        )
        return 1
    if not mounted_ext4_source_matches_uuid(mounted, expected_uuid):
        print(
            f"persistent journal unavailable: mounted source "
            f"{mounted['source']} (device {mounted.get('device_number', 'unknown')}) "
            f"does not contain STORAGE UUID {expected_uuid}",
            file=sys.stderr,
        )
        return 1

    persistent = storage / ".cache/log/journal"
    journal_link = Path(os.environ.get("KIDDOS_JOURNAL_LINK", "/var/log/journal"))
    try:
        persistent.mkdir(parents=True, exist_ok=True)
        os.chmod(persistent, 0o2755)
        journal_link.parent.mkdir(parents=True, exist_ok=True)
        if journal_link.is_symlink():
            if journal_link.resolve() == persistent.resolve():
                return 0
            journal_link.unlink()
        elif journal_link.exists():
            if not journal_link.is_dir() or any(journal_link.iterdir()):
                raise OSError("temporary journal directory is not empty")
            journal_link.rmdir()
        journal_link.symlink_to(persistent)
        return 0
    except OSError as error:
        print(f"persistent journal unavailable: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
