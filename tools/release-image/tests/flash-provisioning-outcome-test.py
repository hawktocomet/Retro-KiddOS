#!/usr/bin/env python3
"""Exercise card safety selection and non-destructive eject outcomes."""

from __future__ import annotations

import importlib.util
from pathlib import Path
from types import SimpleNamespace


ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools/release-image/flash-test-card-linux.py"
SPEC = importlib.util.spec_from_file_location("kiddos_flash_test_card", SCRIPT)
assert SPEC and SPEC.loader
FLASH = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(FLASH)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def disk(kind: str = "usb", *, serial: str = "reader-123", mounted: bool = False,
         final: bool = False):
    parts = []
    if final:
        for start, sectors, part_type, filesystem in FLASH.CANDIDATE_PARTITIONS:
            parts.append({
                "type": "part", "start": start, "sectors": sectors,
                "parttype": part_type, "fstype": filesystem, "children": [],
                "mountpoints": ["/media/kiddos"] if mounted else [],
            })
    else:
        parts = [{
            "type": "part", "fstype": "vfat", "parttype": "0xc",
            "children": [], "mountpoints": ["/media/kiddos"] if mounted else [],
        }]
    return {
        "type": "disk", "name": "/dev/mmcblk0" if kind == "mmc" else "/dev/sdb",
        "tran": kind, "size": FLASH.CARD_BYTES, "serial": serial,
        "model": "SD/MMC", "ro": False, "rm": True, "log-sec": 512,
        "pttype": "dos", "mountpoints": [], "children": parts,
    }


def test_selection() -> None:
    usb_path = Path("/dev/sdb")
    usb = disk()
    require(FLASH.select_card([usb], "reader-123", usb_path, "usb") == usb,
            "valid initial USB test card was rejected")
    require(FLASH.select_card([disk(final=True)], "reader-123", usb_path,
                              "usb") is not None,
            "previously provisioned USB test card was rejected")
    require(FLASH.select_card([disk(final=True)], "reader-123", usb_path,
                              "usb", after_write=True) is not None,
            "verified candidate layout was rejected after writing")

    bad_final = disk(final=True)
    bad_final["children"][0]["start"] += 1
    for invalid, serial, kind, description, after_write in (
        (disk(serial="other"), "reader-123", "usb", "wrong serial", False),
        (disk(kind="mmc"), "reader-123", "usb", "wrong transport", False),
        (disk(mounted=True), "reader-123", "usb", "mounted partition", False),
        (bad_final, "reader-123", "usb", "unexpected post-write layout", True),
    ):
        try:
            FLASH.select_card([invalid], serial, usb_path, kind,
                              after_write=after_write)
        except ValueError:
            pass
        else:
            raise AssertionError(f"unsafe card was accepted: {description}")


def test_safe_removal_outcomes() -> None:
    calls = []

    def success(command, **_kwargs):
        calls.append(command)
        return SimpleNamespace(returncode=0, stdout="", stderr="")

    status, _ = FLASH.safe_removal_status(
        "usb", Path("/dev/disk/by-id/usb-reader-123"), Path("/dev/sdb"),
        runner=success,
    )
    require(status == "COMPLETE" and len(calls) == 1 and
            calls[0][:2] == ["udisksctl", "power-off"],
            "USB safe removal did not require successful UDisks power-off")

    def failure(command, **_kwargs):
        calls.append(command)
        return SimpleNamespace(returncode=1, stdout="", stderr="unsupported")

    status, detail = FLASH.safe_removal_status(
        "usb", Path("/dev/disk/by-id/usb-reader-123"), Path("/dev/sdb"),
        runner=failure,
    )
    require(status == "OWNER_INTERVENTION" and detail == "unsupported",
            "USB power-off failure was reported as completed removal")

    calls.clear()
    status, detail = FLASH.safe_removal_status(
        "mmc", Path("/dev/disk/by-id/mmc-SD64G_0x1234"), Path("/dev/mmcblk0"),
        runner=failure,
    )
    require(status == "OWNER_INTERVENTION" and not calls and
            "native SD reader" in detail,
            "native reader failure was not classified for owner intervention")


def test() -> None:
    require(FLASH.IMAGE_BYTES == FLASH.CARD_BYTES,
            "factory image length no longer matches the pinned candidate geometry")
    test_selection()
    test_safe_removal_outcomes()
    print("PASS: card identity/layout checks and explicit safe-removal outcomes")


if __name__ == "__main__":
    test()
