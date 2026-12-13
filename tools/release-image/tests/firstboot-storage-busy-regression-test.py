#!/usr/bin/env python3
"""Exercise the first-boot journal gate and real Linux mount busy semantics."""

from __future__ import annotations

import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[3]
BUILDER_PATH = ROOT / "tools/release-image/build-owned-boot.py"
SPEC = importlib.util.spec_from_file_location("kiddos_factory_builder", BUILDER_PATH)
assert SPEC and SPEC.loader
BUILDER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILDER)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def verify_service_order_and_gate() -> None:
    journal = (ROOT / "tools/release-image/system/kiddos-journal-storage.service").read_text()
    resize = (ROOT / "tools/release-image/system/kiddos-firstboot-resize.service").read_text()
    games = (ROOT / "tools/release-image/system/storage-roms.mount").read_text()
    target = (ROOT / "tools/release-image/system/kiddos.target").read_text()
    require("kiddos-journal-storage.service" in BUILDER.FIRSTBOOT_GATED_UNITS,
            "persistent journal setup is missing from first-boot STORAGE gates")
    require("After=var.mount local-fs.target storage.mount" in journal and
            "Before=systemd-journal-flush.service" in journal,
            "journal service ordering changed unexpectedly")
    require("After=local-fs.target storage.mount systemd-udevd.service" in resize and
            "Before=storage-roms.mount kiddos.target" in resize and
            "After=local-fs.target storage.mount kiddos-firstboot-resize.service" in games and
            "Requires=kiddos-firstboot-resize.service" in target,
            "first-boot resize is not ordered ahead of GAMES and KiddOS startup")

    with tempfile.TemporaryDirectory(prefix="kiddos-firstboot-gates-") as temporary:
        rootfs = Path(temporary)
        BUILDER.install_firstboot_gates(rootfs)
        BUILDER.verify_firstboot_gates(rootfs)
        gate = rootfs / (
            "usr/lib/systemd/system/kiddos-journal-storage.service.d/"
            "10-kiddos-firstboot.conf"
        )
        require(gate.read_text(encoding="ascii") == BUILDER.FIRSTBOOT_GATE_CONTENT,
                "generated journal gate does not require both first-boot markers to clear")


def verify_real_mounted_filesystem_behavior() -> None:
    """An open journal handle must block ordinary unmount, then release cleanly."""
    child = r'''
import os
import subprocess
import sys

mountpoint = sys.argv[1]
os.mkdir(mountpoint)
subprocess.run(["mount", "-t", "tmpfs", "-o", "size=4m", "tmpfs", mountpoint], check=True)
mounted = True
handle = None
try:
    journal = os.path.join(mountpoint, "system.journal")
    handle = open(journal, "wb")
    handle.write(b"first-boot persistent journal regression\n")
    handle.flush()
    blocked = subprocess.run(["umount", mountpoint], capture_output=True, text=True)
    if blocked.returncode == 0 or "busy" not in blocked.stderr.lower():
        raise SystemExit("ordinary umount did not report the open journal as busy")
    handle.close()
    handle = None
    subprocess.run(["umount", mountpoint], check=True)
    mounted = False
    print("PASS: a real mounted filesystem rejects ordinary unmount while a journal file is open")
finally:
    if handle is not None:
        handle.close()
    if mounted:
        subprocess.run(["umount", mountpoint], check=False)
'''
    with tempfile.TemporaryDirectory(prefix="kiddos-mounted-storage-") as temporary:
        mountpoint = str(Path(temporary) / "storage")
        command = [
            "unshare", "--user", "--map-root-user", "--mount", "--",
            sys.executable, "-c", child, mountpoint,
        ]
        result = subprocess.run(command, capture_output=True, text=True, timeout=15)
        if result.returncode:
            raise AssertionError(
                "real mounted-filesystem regression failed: " +
                (result.stderr.strip() or result.stdout.strip())
            )
        require("PASS: a real mounted filesystem" in result.stdout,
                "mounted-filesystem regression did not report success")
        print(result.stdout.strip())


def main() -> None:
    verify_service_order_and_gate()
    verify_real_mounted_filesystem_behavior()
    print("PASS: journal STORAGE gate and first-boot service ordering")


if __name__ == "__main__":
    main()
