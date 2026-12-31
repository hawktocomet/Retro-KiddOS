#!/usr/bin/env python3
"""Verify journal placement mount diagnostics and success without host mounts."""

from __future__ import annotations

import os
from pathlib import Path
import importlib.util
import stat
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import uuid


ROOT = Path(__file__).resolve().parents[3]
PROGRAM = ROOT / "tools/release-image/system/kiddos-journal-storage.py"
UNIT = ROOT / "tools/release-image/system/kiddos-journal-storage.service"
STORAGE_UUID = "66a1cba6-bd6c-4d85-8545-c508246ae2ee"
SYSTEM_DIR = PROGRAM.parent
sys.path.insert(0, str(SYSTEM_DIR))
import kiddos_mountinfo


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


def test_direct_ext4_identity() -> None:
    superblock = bytearray(2048)
    superblock[1024 + 0x38:1024 + 0x3A] = b"\x53\xef"
    superblock[1024 + 0x68:1024 + 0x78] = uuid.UUID(STORAGE_UUID).bytes
    device_number = os.makedev(179, 2)
    info = SimpleNamespace(st_mode=stat.S_IFBLK | 0o600,
                           st_rdev=device_number)
    mount = {"source": "/dev/mmcblk0p2", "device_number": "179:2"}
    kwargs = {
        "stat_fn": lambda _path: info,
        "open_fn": lambda _path, _flags: 9,
        "fstat_fn": lambda _fd: info,
        "pread_fn": lambda _fd, count, offset:
            bytes(superblock[offset:offset + count]),
        "close_fn": lambda _fd: None,
    }
    require(kiddos_mountinfo.mounted_ext4_source_matches_uuid(
                mount, STORAGE_UUID, **kwargs),
            "direct ext4 superblock UUID check rejected the mounted source")
    require(not kiddos_mountinfo.mounted_ext4_source_matches_uuid(
                {**mount, "device_number": "179:3"}, STORAGE_UUID, **kwargs),
            "source with a mismatched mountinfo device number was accepted")
    require(not kiddos_mountinfo.mounted_ext4_source_matches_uuid(
                mount, "00000000-0000-0000-0000-000000000001", **kwargs),
            "wrong STORAGE UUID was accepted")


def test() -> None:
    unit = UNIT.read_text(encoding="utf-8")
    require("After=var.mount storage.mount" in unit and
            "local-fs.target" not in unit and
            "Before=systemd-journal-flush.service" in unit and
            "RequiresMountsFor" not in unit and "Requires=" not in unit,
            "journal service must use exact mount readiness without requiring STORAGE")

    with TemporaryDirectory(prefix="kiddos-journal-storage-test-") as temporary:
        root = Path(temporary)
        env, storage, link = fixture(root, source_link=False)
        result = run(env)
        require(result.returncode == 1 and "does not contain STORAGE UUID" in result.stderr,
                "unverified mounted source did not produce a specific nonfatal diagnostic")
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
        spec = importlib.util.spec_from_file_location("kiddos_journal_storage", PROGRAM)
        assert spec and spec.loader
        program = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(program)
        program.find_mount = lambda _path: {
            "source": "/dev/mmcblk0p2", "device_number": "179:2",
            "fstype": "ext4",
        }
        program.mounted_ext4_source_matches_uuid = lambda _mount, _uuid: True
        previous_environment = os.environ.copy()
        os.environ.update(env)
        try:
            result = program.main()
        finally:
            os.environ.clear()
            os.environ.update(previous_environment)
        persistent = storage / ".cache/log/journal"
        require(result == 0, "valid STORAGE setup failed")
        require(persistent.is_dir() and (persistent.stat().st_mode & 0o7777) == 0o2755,
                "persistent journal directory mode differs from the expected contract")
        require(link.is_symlink() and link.resolve() == persistent.resolve(),
                "journal path does not link to verified STORAGE")

    print("PASS: direct optional mount ordering, identity failure diagnostics, and journal placement")


if __name__ == "__main__":
    test_direct_ext4_identity()
    test()
