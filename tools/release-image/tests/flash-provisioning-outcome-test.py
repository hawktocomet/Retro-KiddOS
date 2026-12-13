#!/usr/bin/env python3
"""Exercise flash card geometry, transport identity, and eject outcomes."""

from __future__ import annotations

import copy
import contextlib
import io
import importlib.util
from pathlib import Path
import struct
from types import SimpleNamespace
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools/release-image/flash-test-card-linux.py"
SPEC = importlib.util.spec_from_file_location("kiddos_flash_test_card", SCRIPT)
assert SPEC and SPEC.loader
FLASH = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(FLASH)

MMC_SERIAL = "0x237f9ad1"
TEST_CARD_BYTES = 8_000_000_000
MMC_BY_ID = Path(f"/dev/disk/by-id/mmc-SU08G_{MMC_SERIAL}")


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def disk(kind: str = "usb", *, serial: str = "reader-123", mounted: bool = False,
         final: bool = False):
    parts = []
    if final:
        for start, sectors, part_type, filesystem in FLASH.CANDIDATE_PARTITIONS:
            parts.append({
                "type": "part", "start": start, "size": sectors * 512,
                "log-sec": 512, "parttype": part_type, "fstype": filesystem,
                "children": [], "mountpoints": ["/media/kiddos"] if mounted else [],
            })
    else:
        parts = [{
            "type": "part", "fstype": "vfat", "parttype": "0xc",
            "children": [], "mountpoints": ["/media/kiddos"] if mounted else [],
        }]
    native = kind == "mmc"
    return {
        "type": "disk", "name": "/dev/mmcblk0" if native else "/dev/sdb",
        "tran": kind, "size": TEST_CARD_BYTES, "serial": serial,
        "model": None if native else "SD/MMC", "ro": False,
        "rm": False if native else True, "log-sec": 512,
        "pttype": "dos", "mountpoints": [], "children": parts,
    }


def mmc_metadata(serial=MMC_SERIAL, *, card_type="SD", removable="removable",
                 name="SU08G", host=True):
    suffix = "/mmc_host/mmc0/mmc0:e624"
    if not host:
        suffix = "/platform/other/device"
    base = "/sys/devices/pci0000:00/0000:02:00.0/rtsx_pci_sdmmc.0"
    return {
        "sysfs_block_path": base + suffix + "/block/mmcblk0",
        "sysfs_device_path": base + suffix,
        "sysfs_type": card_type, "sysfs_removable": "0",
        "sysfs_device_removable": removable, "sysfs_serial": serial,
        "sysfs_name": name,
        "udev": {
            "MMC_TYPE": card_type, "ID_SERIAL": serial, "ID_NAME": name,
            "ID_DRIVE_FLASH_SD": "1", "ID_DRIVE_MEDIA_FLASH_SD": "1",
        },
    }


def usb_metadata(serial="reader-123"):
    path = "/sys/devices/pci0000:00/usb1/1-2/1-2:1.0/host0/target0:0:0/0:0:0:0"
    return {
        "sysfs_block_path": path + "/block/sdb",
        "sysfs_device_path": path,
        "sysfs_type": "", "sysfs_removable": "1",
        "sysfs_device_removable": "1", "sysfs_serial": serial,
        "sysfs_name": "SD/MMC",
        "udev": {"ID_BUS": "usb", "ID_SERIAL_SHORT": serial},
    }


def choose(records, card, serial, kind, by_id, metadata, *, after_write=False):
    return FLASH.select_card(records, serial, Path(card["name"]), kind,
                             by_id=by_id, metadata=metadata,
                             after_write=after_write)


def test_native_mmc_metadata_and_layout() -> None:
    card = disk("mmc", serial=MMC_SERIAL, final=True)
    chosen = choose([card], card, MMC_SERIAL, "mmc", MMC_BY_ID,
                    mmc_metadata())
    require(chosen is card, "actual Arch native MMC metadata was rejected")
    expected_sizes = (2_147_483_648, 536_870_912)
    require(tuple(part["size"] for part in card["children"]) == expected_sizes,
            "MMC regression fixture no longer matches actual lsblk byte sizes")
    require(FLASH.candidate_layout(card["children"]),
            "partition sectors were not derived from byte sizes")

    bad_mmc_type = mmc_metadata()
    bad_mmc_type["udev"]["MMC_TYPE"] = "MMC"
    for metadata, by_id, modified_disk, description in (
        (mmc_metadata(serial="wrong"), MMC_BY_ID, card, "sysfs serial"),
        (bad_mmc_type, MMC_BY_ID, card, "udev/MMC type mismatch"),
        (mmc_metadata(removable="fixed"), MMC_BY_ID, card, "non-removable media"),
        (mmc_metadata(host=False), MMC_BY_ID, card, "missing mmc_host ancestry"),
        (mmc_metadata(), Path("/dev/disk/by-id/mmc-OTHER_0x237f9ad1"), card,
         "wrong stable ID"),
    ):
        try:
            choose([modified_disk], modified_disk, MMC_SERIAL, "mmc", by_id,
                   metadata, after_write=True)
        except ValueError:
            pass
        else:
            raise AssertionError(f"unsafe native MMC metadata accepted: {description}")


def test_partition_byte_geometry() -> None:
    parts = []
    for start, sectors, part_type, filesystem in FLASH.CANDIDATE_PARTITIONS:
        parts.append({"type": "part", "start": start, "size": sectors * 512,
                      "log-sec": 512, "parttype": part_type,
                      "fstype": filesystem, "children": []})
    require(FLASH.candidate_layout(parts), "byte-size partition fixture was rejected")
    parts[1]["size"] += 512
    require(not FLASH.candidate_layout(parts),
            "one-sector partition geometry drift was accepted")
    parts[1]["size"] -= 512
    parts[1]["log-sec"] = 4096
    require(not FLASH.candidate_layout(parts),
            "unexpected logical sector size was accepted")
    parts[1]["log-sec"] = 512
    parts[1]["size"] += 1
    require(not FLASH.candidate_layout(parts),
            "non-sector-aligned byte size was accepted")
    parts[1]["size"] -= 1
    del parts[1]["log-sec"]
    require(not FLASH.candidate_layout(parts),
            "missing logical-sector metadata was accepted")


def test_usb_and_common_safety() -> None:
    by_id = Path("/dev/disk/by-id/usb-reader_reader-123-0:0")
    initial = disk()
    require(choose([initial], initial, "reader-123", "usb", by_id,
                    usb_metadata()) is initial,
            "valid USB test card was rejected")
    final = disk(final=True)
    require(choose([final], final, "reader-123", "usb", by_id,
                    usb_metadata(), after_write=True) is final,
            "candidate USB layout was rejected after writing")

    wrong_udev = usb_metadata()
    wrong_udev["udev"]["ID_BUS"] = "ata"
    wrong_usb_path = usb_metadata()
    wrong_usb_path["sysfs_block_path"] = "/sys/devices/platform/scsi/block/sdb"
    wrong_removable = usb_metadata()
    wrong_removable["sysfs_removable"] = "0"
    read_only = copy.deepcopy(initial)
    read_only["ro"] = True
    wrong_sector = copy.deepcopy(initial)
    wrong_sector["log-sec"] = 4096
    wrong_capacity = copy.deepcopy(initial)
    wrong_capacity["size"] = FLASH.MIN_CARD_BYTES - 512
    malformed_layout = disk(final=True)
    malformed_layout["children"][0]["start"] += 1
    cases = (
        (disk(serial="other"), "reader-123", usb_metadata(), by_id, False,
         "wrong serial"),
        (disk(kind="mmc"), "reader-123", usb_metadata(), by_id, False,
         "wrong transport"),
        (disk(mounted=True), "reader-123", usb_metadata(), by_id, False,
         "mounted partition"),
        (malformed_layout, "reader-123", usb_metadata(), by_id, False,
         "unexpected pre-write layout"),
        (initial, "reader-123", wrong_udev, by_id, False, "wrong USB bus"),
        (initial, "reader-123", wrong_usb_path, by_id, False,
         "USB sysfs ancestry"),
        (initial, "reader-123", wrong_removable, by_id, False,
         "non-removable USB reader"),
        (read_only, "reader-123", usb_metadata(), by_id, False,
         "read-only target"),
        (wrong_sector, "reader-123", usb_metadata(), by_id, False,
         "wrong device logical sector size"),
        (wrong_capacity, "reader-123", usb_metadata(), by_id, False,
         "wrong target capacity"),
        (initial, "reader-123", usb_metadata(),
         Path("/dev/disk/by-id/mmc-wrong"), False, "wrong by-id transport"),
    )
    for invalid, serial, metadata, link, after_write, description in cases:
        try:
            choose([invalid], invalid, serial, "usb", link, metadata,
                   after_write=after_write)
        except ValueError:
            pass
        else:
            raise AssertionError(f"unsafe USB test card was accepted: {description}")


def test_actual_host_metadata_if_present() -> None:
    if not MMC_BY_ID.is_symlink():
        return
    path = MMC_BY_ID.resolve(strict=True)
    disk_state, metadata = FLASH.inspect(MMC_SERIAL, path, "mmc", MMC_BY_ID)
    repeated_disk, repeated_metadata = FLASH.inspect(
        MMC_SERIAL, path, "mmc", MMC_BY_ID)
    require(disk_state == repeated_disk and metadata == repeated_metadata,
            "repeated live inspections reported a spurious identity/layout change")
    require(FLASH.MIN_CARD_BYTES <= disk_state["size"] <= FLASH.MAX_CARD_BYTES and
            metadata["sysfs_serial"] == MMC_SERIAL and metadata["sysfs_name"] == "SU08G",
            "live host MMC identity differs from the regression target")


def test_udev_order_and_preflight_diagnostics() -> None:
    first_properties = {
        "DEVLINKS": "/dev/disk/by-id/card /dev/disk/by-path/reader",
        "TAGS": ":systemd: :seat:",
        "CURRENT_TAGS": ":seat: :systemd:",
        "ID_SERIAL": MMC_SERIAL,
    }
    second_properties = {
        "DEVLINKS": "/dev/disk/by-path/reader /dev/disk/by-id/card",
        "TAGS": ":seat: :systemd:",
        "CURRENT_TAGS": ":systemd: :seat:",
        "ID_SERIAL": MMC_SERIAL,
    }
    first = FLASH.canonicalize_udev_properties(first_properties)
    second = FLASH.canonicalize_udev_properties(second_properties)
    require(first == second,
            "order-only changes to udev set properties were treated as identity changes")

    expected_device = {"size": TEST_CARD_BYTES, "log-sec": 512}
    observed_device = {"size": TEST_CARD_BYTES - 512, "log-sec": 512}
    expected_metadata = {"sysfs_serial": MMC_SERIAL, "udev": {"ID_SERIAL": MMC_SERIAL}}
    observed_metadata = {"sysfs_serial": "other", "udev": {"ID_SERIAL": "other"}}
    differences = FLASH.device_state_differences(
        10, 11, Path("/dev/mmcblk0"), Path("/dev/sdb"),
        TEST_CARD_BYTES - 512, 4096, expected_device, observed_device,
        expected_metadata, observed_metadata,
    )
    require(any("block device identity (st_rdev): expected=10; observed=11" in item
                for item in differences),
            "preflight diagnostics omitted expected/observed block identity")
    require(any("device capacity bytes:" in item and "expected=" in item and
                "observed=" in item for item in differences),
            "preflight diagnostics omitted expected/observed capacity")
    require(any("stable by-id resolved path:" in item and "expected=" in item and
                "observed=" in item for item in differences),
            "preflight diagnostics omitted expected/observed by-id path")
    require(any("logical sector size bytes (lsblk): expected=512; observed=4096" in item
                for item in differences),
            "preflight diagnostics omitted expected/observed sector size")
    require(any("lsblk.size:" in item and "expected=" in item and
                "observed=" in item for item in differences),
            "preflight diagnostics omitted the changed lsblk field")
    require(any("sysfs/udev.sysfs_serial:" in item and "expected=" in item and
                "observed=" in item for item in differences),
            "preflight diagnostics omitted changed sysfs identity")
    require(any("sysfs/udev.udev.ID_SERIAL:" in item and "expected=" in item and
                "observed=" in item for item in differences),
            "preflight diagnostics omitted changed udev identity")


def simulate_preflight(initial, current=None, *, capacity=TEST_CARD_BYTES,
                       sector_size=512, descriptor_identity=None):
    """Run preflight with live card metadata and simulated privileged ioctls."""
    path = MMC_BY_ID.resolve(strict=True)
    current = initial if current is None else current
    snapshots = [copy.deepcopy(initial), copy.deepcopy(current)]
    opened = []
    stdout = io.StringIO()
    actual_rdev = path.stat().st_rdev
    descriptor_identity = (actual_rdev if descriptor_identity is None
                           else descriptor_identity)

    def fake_open(target, flags):
        opened.append((Path(target), flags))
        return 734

    def fake_ioctl(_descriptor, request, _argument=0, _mutate=False):
        if request == 0x80081272:  # BLKGETSIZE64
            return struct.pack("=Q", capacity)
        if request == 0x1268:  # BLKSSZGET
            return struct.pack("=I", sector_size)
        raise AssertionError(f"unexpected ioctl request: {request:#x}")

    error = None
    with patch.object(FLASH, "verify_image") as verify_image, \
            patch.object(FLASH, "inspect", side_effect=lambda *_a, **_k: snapshots.pop(0)), \
            patch.object(FLASH.os, "open", side_effect=fake_open), \
            patch.object(FLASH.os, "fstat",
                         return_value=SimpleNamespace(st_rdev=descriptor_identity)), \
            patch.object(FLASH.os, "close"), \
            patch.object(FLASH.fcntl, "ioctl", side_effect=fake_ioctl), \
            contextlib.redirect_stdout(stdout):
        try:
            result = FLASH.preflight(
                Path("/simulated/pinned-image.img"), "a" * 64,
                MMC_BY_ID, MMC_SERIAL,
            )
        except ValueError as exception:
            result = None
            error = str(exception)
        verify_image.assert_called_once_with(
            Path("/simulated/pinned-image.img"), "a" * 64)
    return result, stdout.getvalue(), error, opened


def test_end_to_end_privileged_preflight_with_live_mmc() -> None:
    if not MMC_BY_ID.is_symlink():
        return
    path = MMC_BY_ID.resolve(strict=True)
    actual = FLASH.inspect(MMC_SERIAL, path, "mmc", MMC_BY_ID)

    result, output, error, opened = simulate_preflight(actual)
    require(result == 0 and error is None and "PREFLIGHT_OK" in output,
            f"successful privileged preflight simulation failed: {error or output}")
    require(len(opened) == 1 and
            opened[0][1] & FLASH.os.O_ACCMODE == FLASH.os.O_RDONLY,
            "preflight did not open the target read-only")

    _, _, error, _ = simulate_preflight(actual, capacity=TEST_CARD_BYTES + 512)
    require(error is not None and "device capacity bytes:" in error and
            f"expected={TEST_CARD_BYTES}" in error and
            f"observed={TEST_CARD_BYTES + 512}" in error,
            "genuine capacity mismatch did not fail with diagnostics")

    _, _, error, _ = simulate_preflight(actual, sector_size=4096)
    require(error is not None and
            "logical sector size bytes (required): expected=512; observed=4096" in error,
            "genuine sector-size mismatch did not fail with diagnostics")

    changed_metadata = copy.deepcopy(actual)
    changed_metadata[1]["sysfs_serial"] = "different-card"
    _, _, error, _ = simulate_preflight(actual, changed_metadata)
    require(error is not None and
            "sysfs/udev.sysfs_serial: expected='0x237f9ad1'; observed='different-card'" in error,
            "genuine native-card identity change did not fail with diagnostics")

    changed_layout = copy.deepcopy(actual)
    changed_layout[0]["children"][0]["size"] -= 512
    _, _, error, _ = simulate_preflight(actual, changed_layout)
    require(error is not None and "lsblk.children[0].size:" in error,
            "genuine partition-layout change did not fail with diagnostics")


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
        "mmc", MMC_BY_ID, Path("/dev/mmcblk0"), runner=failure,
    )
    require(status == "OWNER_INTERVENTION" and not calls and
            "native SD reader" in detail,
            "native reader failure was not classified for owner intervention")


def test() -> None:
    require(FLASH.IMAGE_BYTES < TEST_CARD_BYTES and
            FLASH.IMAGE_BYTES < FLASH.MIN_CARD_BYTES and
            FLASH.MIN_CARD_BYTES < FLASH.MAX_CARD_BYTES,
            "compact image/capacity bounds are inconsistent")
    test_native_mmc_metadata_and_layout()
    test_partition_byte_geometry()
    test_usb_and_common_safety()
    test_actual_host_metadata_if_present()
    test_udev_order_and_preflight_diagnostics()
    test_end_to_end_privileged_preflight_with_live_mmc()
    test_safe_removal_outcomes()
    print("PASS: MMC/USB identity, byte-derived geometry, and safe-removal outcomes")


if __name__ == "__main__":
    test()
