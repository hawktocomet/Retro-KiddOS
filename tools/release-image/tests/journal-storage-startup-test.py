#!/usr/bin/env python3
"""Verify journal placement mount diagnostics and success without host mounts."""

from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[3]
PROGRAM = ROOT / "tools/release-image/system/kiddos-journal-storage.py"
UNIT = ROOT / "tools/release-image/system/kiddos-journal-storage.service"
STORAGE_UUID = "66a1cba6-bd6c-4d85-8545-c508246ae2ee"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def fixture(root: Path, *, filesystem: str = "ext4",
            source_link: bool = True, mounted: bool = True):
    root.mkdir(parents=True, exist_ok=True)
    storage = root / "storage"
    storage.mkdir()
    source = root / "dev/mmcblk0p2"
    source.parent.mkdir()
    source.touch()
    uuid_dir = root / "dev/disk/by-uuid"
    uuid_dir.mkdir(parents=True)
    if source_link:
        (uuid_dir / STORAGE_UUID).symlink_to(source)
    mountinfo = root / "mountinfo"
    if mounted:
        mountinfo.write_text(
            f"36 25 179:2 / {storage} rw,relatime - {filesystem} {source} rw\n",
            encoding="utf-8",
        )
    else:
        mountinfo.write_text("25 1 8:1 / / rw,relatime - ext4 /dev/root rw\n",
                             encoding="utf-8")
    link = root / "var/log/journal"
    environment = os.environ.copy()
    environment.update({
        "KIDDOS_JOURNAL_STORAGE": str(storage),
        "KIDDOS_JOURNAL_STORAGE_UUID": STORAGE_UUID,
        "KIDDOS_JOURNAL_LINK": str(link),
        "KIDDOS_MOUNTINFO_PATH": str(mountinfo),
        "KIDDOS_DEVICE_UUID_DIR": str(uuid_dir),
    })
    return environment, storage, link


def run(environment: dict[str, str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run([sys.executable, str(PROGRAM)], env=environment,
                          capture_output=True, text=True, timeout=5)


def test() -> None:
    unit = UNIT.read_text(encoding="utf-8")
    require("After=var.mount local-fs.target storage.mount" in unit and
            "Before=systemd-journal-flush.service" in unit and
            "RequiresMountsFor" not in unit and "Requires=" not in unit,
            "journal service must order after STORAGE without requiring it")

    with TemporaryDirectory(prefix="kiddos-journal-storage-test-") as temporary:
        root = Path(temporary)
        env, storage, link = fixture(root, source_link=False)
        result = run(env)
        require(result.returncode == 1 and "does not resolve to STORAGE UUID" in result.stderr,
                "missing UUID link did not produce a specific nonfatal diagnostic")
        require(not link.exists() and not (storage / ".cache/log/journal").exists(),
                "failed identity validation changed journal paths")

        env, _, _ = fixture(root / "wrong-fstype", filesystem="exfat")
        result = run(env)
        require(result.returncode == 1 and "uses exfat, expected ext4" in result.stderr,
                "wrong filesystem did not produce a specific diagnostic")

        env, _, _ = fixture(root / "unmounted", mounted=False)
        result = run(env)
        require(result.returncode == 1 and "is not mounted" in result.stderr,
                "missing STORAGE mount did not produce a specific diagnostic")

        env, storage, link = fixture(root / "ready")
        result = run(env)
        persistent = storage / ".cache/log/journal"
        require(result.returncode == 0, f"valid STORAGE setup failed: {result.stderr}")
        require(persistent.is_dir() and (persistent.stat().st_mode & 0o7777) == 0o2755,
                "persistent journal directory mode differs from the expected contract")
        require(link.is_symlink() and link.resolve() == persistent.resolve(),
                "journal path does not link to verified STORAGE")

    print("PASS: direct optional mount ordering, identity failure diagnostics, and journal placement")


if __name__ == "__main__":
    test()
