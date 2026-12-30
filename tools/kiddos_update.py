"""Guarded command-line frontend for the existing Linux OS updater."""
from __future__ import annotations

import argparse
import os
import pwd
from pathlib import Path
import sys
import zipfile

import kiddos_install as installer
import kiddos_os_bundle as bundle_ops


def resolve_target(device: str, rows: list[dict] | None = None) -> dict:
    """Resolve one explicitly named physical removable KiddOS card."""
    if not device.startswith("/dev/"):
        raise RuntimeError("Target must be an explicit Linux /dev block-device path.")
    requested = os.path.realpath(device)
    candidates = installer.linux_candidates(
        installer.linux_rows() if rows is None else rows)
    matches = [target for target in candidates
               if os.path.realpath(target["id"]) == requested]
    if len(matches) != 1:
        raise RuntimeError(
            "Target is not one unambiguous removable physical disk. "
            "Check /dev path, card layout and device connection.")
    target = matches[0]
    installer.linux_partitions(target)
    return target


def invoking_uid() -> int | None:
    for name in ("PKEXEC_UID", "SUDO_UID"):
        value = os.environ.get(name, "")
        if value:
            if not value.isdecimal():
                raise RuntimeError(f"Invalid {name} value.")
            return int(value)
    return None


def default_backup_dir(owner: int | None = None) -> Path:
    home = Path(pwd.getpwuid(owner).pw_dir) if owner is not None else Path.home()
    return home / "KiddOS-Backups"


def print_progress(percent: float, message: str) -> None:
    print(f"[{percent:5.1f}%] {message}", flush=True)


def update_device(device: str, source: Path, backup_dir: Path | None = None,
                  do_backup: bool = True, owner: int | None = None) -> None:
    source = Path(source).expanduser().resolve()
    if not source.is_file() or source.suffix.lower() != ".zip":
        raise RuntimeError("Choose an existing KiddOS OS update .zip file.")

    # Reject an incomplete or malformed bundle before touching card mounts.
    with zipfile.ZipFile(source) as archive:
        bundle_ops.read_manifest(archive)

    target = resolve_target(device)
    installer.linux_update(
        target, source, backup_dir or default_backup_dir(owner), do_backup,
        owner, notify=print_progress)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        prog="kiddos-update",
        description="Safely install a verified KiddOS update ZIP on a removable SD card.")
    parser.add_argument("device", help="explicit card device, for example /dev/mmcblk0")
    parser.add_argument("update_zip", type=Path,
                        help="coherent KiddOS OS update ZIP")
    parser.add_argument("--backup-dir", type=Path,
                        help="host directory for verified STORAGE and rollback backups")
    parser.add_argument("--no-backup", action="store_true",
                        help="skip the STORAGE backup; rollback file backups remain enabled")
    args = parser.parse_args(argv)

    if os.name != "posix":
        print("kiddos-update supports Linux only; use Media Manager on Windows.",
              file=sys.stderr)
        return 2
    if os.geteuid() != 0:
        print("Run with sudo so the guarded installer can mount and update the card.",
              file=sys.stderr)
        return 2
    try:
        owner = invoking_uid()
        update_device(args.device, args.update_zip, args.backup_dir,
                      not args.no_backup, owner)
    except Exception as error:
        print(f"kiddos-update: {error}", file=sys.stderr, flush=True)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
