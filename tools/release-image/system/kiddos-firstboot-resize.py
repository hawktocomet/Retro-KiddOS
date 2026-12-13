#!/usr/bin/env python3
"""Expand compact KiddOS STORAGE and create GAMES on the first boot only."""

from __future__ import annotations

import os
from pathlib import Path
import re
import subprocess
import sys
import time


STORAGE = Path("/storage")
SYS_CLASS_BLOCK = Path("/sys/class/block")
PROC_MOUNTS = Path("/proc/self/mounts")
MARKER = ".please_resize_me"
STATE = ".kiddos-firstboot-resize-state"
STATE_CONTENT = "KIDDOS_EXPANDABLE_FACTORY_V1\n"
SECTOR_BYTES = 512
MIN_GAMES_SECTORS = 2_097_152  # Require at least 1 GiB for GAMES.
MAX_MBR_SECTORS = 0xFFFFFFFF
P1_START, P1_SIZE = 32768, 4_194_304
P2_START, INITIAL_P2_SIZE = 4_227_072, 1_048_576
P2_END_SECTOR, EXPANDED_P2_SIZE = 6_291_456, 2_064_385
P3_START = 6_324_224
STORAGE_UUID = "66a1cba6-bd6c-4d85-8545-c508246ae2ee"


class ProvisioningError(RuntimeError):
    pass


def invoke(args: list[str], *, check: bool = True) -> subprocess.CompletedProcess:
    result = subprocess.run(args, check=False, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if check and result.returncode:
        raise ProvisioningError(
            f"{args[0]} failed ({result.returncode}): {result.stdout.strip()}"
        )
    return result


def integer(path: Path, description: str) -> int:
    try:
        value = path.read_text(encoding="ascii").strip()
    except OSError as error:
        raise ProvisioningError(f"cannot read {description}") from error
    if not re.fullmatch(r"[0-9]+", value):
        raise ProvisioningError(f"invalid {description}")
    return int(value)


def unescape_mount_field(value: str) -> str:
    return re.sub(r"\\([0-7]{3})", lambda match: chr(int(match.group(1), 8)), value)


def mounted_storage_device(mounts: Path, storage: Path = STORAGE,
                           devices: Path = Path("/dev")) -> Path:
    try:
        lines = mounts.read_text(encoding="ascii").splitlines()
    except OSError as error:
        raise ProvisioningError("cannot inspect mounted STORAGE") from error
    for line in lines:
        fields = line.split()
        if len(fields) >= 2 and unescape_mount_field(fields[1]) == str(storage):
            source = Path(unescape_mount_field(fields[0])).resolve()
            try:
                source.relative_to(devices.resolve())
            except ValueError:
                break
            return source
    raise ProvisioningError("STORAGE is not mounted from a block device")


def partition_device(disk: Path, number: int) -> Path:
    suffix = f"p{number}" if disk.name[-1:].isdigit() else str(number)
    return disk.with_name(disk.name + suffix)


def sys_partition(sys_class: Path, device: Path, number: int) -> Path | None:
    candidate = sys_class / device.name
    if not candidate.exists():
        return None
    resolved = candidate.resolve()
    try:
        partition = integer(resolved / "partition", "partition number")
    except ProvisioningError:
        return None
    if partition != number:
        raise ProvisioningError(f"unexpected partition number for {device}")
    return resolved


def filesystem_info(device: Path, run=invoke) -> dict[str, str]:
    result = run(["blkid", "-p", "-o", "export", str(device)], check=False)
    if result.returncode:
        return {}
    return dict(line.split("=", 1) for line in result.stdout.splitlines() if "=" in line)


def wait_partition(sys_class: Path, device: Path, number: int,
                   expected_start: int, expected_size: int,
                   timeout: float = 15.0) -> Path:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        record = sys_partition(sys_class, device, number)
        if record is not None:
            start = integer(record / "start", f"{device.name} start")
            size = integer(record / "size", f"{device.name} size")
            if (start, size) == (expected_start, expected_size):
                return record
        time.sleep(0.1)
    raise ProvisioningError(f"kernel did not expose expected geometry for {device}")


def sync_directory(path: Path) -> None:
    descriptor = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def provision(*, storage: Path = STORAGE, sys_class: Path = SYS_CLASS_BLOCK,
              mounts: Path = PROC_MOUNTS, devices: Path = Path("/dev"), run=invoke,
              wait=wait_partition, request_reboot: bool = True) -> bool:
    marker = storage / MARKER
    state = storage / STATE
    if not marker.exists():
        return False
    if marker.is_symlink() or not marker.is_file() or marker.stat().st_size != 0:
        raise ProvisioningError("first-boot resize marker is not the expected empty file")
    if state.is_symlink() or not state.is_file() or \
            state.read_text(encoding="ascii") != STATE_CONTENT:
        raise ProvisioningError("expandable-image recovery state is missing or invalid")

    part2 = mounted_storage_device(mounts, storage, devices)
    part2_sys = sys_partition(sys_class, part2, 2)
    if part2_sys is None:
        raise ProvisioningError("mounted STORAGE is not partition 2")
    disk_name = part2_sys.parent.name
    disk = devices / disk_name
    disk_sys = sys_class / disk_name
    if not disk_sys.exists():
        raise ProvisioningError("the STORAGE parent disk is not present")

    logical_sector = integer(disk_sys / "queue/logical_block_size", "logical sector size")
    card_sectors = integer(disk_sys / "size", "card capacity")
    p1 = sys_partition(sys_class, partition_device(disk, 1), 1)
    if p1 is None or (integer(p1 / "start", "RETROPIXEL start"),
                      integer(p1 / "size", "RETROPIXEL size")) != (P1_START, P1_SIZE):
        raise ProvisioningError("RETROPIXEL geometry differs from the KiddOS contract")
    if integer(part2_sys / "start", "STORAGE start") != P2_START:
        raise ProvisioningError("STORAGE start differs from the KiddOS contract")
    p2_size = integer(part2_sys / "size", "STORAGE size")
    if p2_size not in (INITIAL_P2_SIZE, EXPANDED_P2_SIZE):
        raise ProvisioningError("STORAGE has an unsupported first-boot geometry")
    if logical_sector != SECTOR_BYTES:
        raise ProvisioningError("KiddOS MBR images require 512-byte logical sectors")
    if card_sectors > MAX_MBR_SECTORS or \
            card_sectors < P3_START + MIN_GAMES_SECTORS:
        raise ProvisioningError("SD card capacity is outside the supported MBR/GAMES range")

    storage_info = filesystem_info(part2, run)
    if (storage_info.get("TYPE"), storage_info.get("LABEL"), storage_info.get("UUID")) != \
            ("ext4", "STORAGE", STORAGE_UUID):
        raise ProvisioningError("STORAGE filesystem identity differs from the KiddOS contract")

    part3 = partition_device(disk, 3)
    p3_sys = sys_partition(sys_class, part3, 3)
    expected_p3_size = card_sectors - P3_START
    if p3_sys is not None:
        p3_geometry = (integer(p3_sys / "start", "GAMES start"),
                       integer(p3_sys / "size", "GAMES size"))
        if p3_geometry != (P3_START, expected_p3_size):
            raise ProvisioningError("existing GAMES partition has unexpected geometry")
        games_info = filesystem_info(part3, run)
        if games_info and (games_info.get("TYPE"), games_info.get("LABEL")) != \
                ("exfat", "GAMES"):
            raise ProvisioningError("existing GAMES filesystem is not the KiddOS exFAT volume")
    else:
        games_info = {}

    run(["umount", str(part2)])
    storage_unmounted = True
    try:
        if p2_size == INITIAL_P2_SIZE:
            run(["parted", "-s", "-a", "optimal", str(disk), "unit", "s",
                 "resizepart", "2", f"{P2_END_SECTOR}s"])
            run(["partprobe", str(disk)])
        wait(sys_class, part2, 2, P2_START, EXPANDED_P2_SIZE)
        check = run(["e2fsck", "-f", "-p", str(part2)], check=False)
        if check.returncode not in (0, 1):
            raise ProvisioningError(f"STORAGE filesystem check failed ({check.returncode})")
        run(["resize2fs", str(part2)])

        if p3_sys is None:
            run(["parted", "-s", "-a", "optimal", str(disk), "unit", "s",
                 "mkpart", "primary", "ntfs", f"{P3_START}s", "100%"])
            run(["partprobe", str(disk)])
        wait(sys_class, part3, 3, P3_START, expected_p3_size)

        games_info = filesystem_info(part3, run)
        if not games_info:
            # The firmware's bundled mkfs.exfat is the legacy mkexfatfs CLI:
            # -n sets the label and -s is sectors per cluster. Keep the
            # firmware tool so first boot needs no newly packaged binary.
            run(["mkfs.exfat", "-n", "GAMES", "-s", "256", str(part3)])
            games_info = filesystem_info(part3, run)
        if (games_info.get("TYPE"), games_info.get("LABEL")) != ("exfat", "GAMES"):
            raise ProvisioningError("new GAMES filesystem failed identity verification")
        run(["udevadm", "trigger", "--action=change", "--sysname-match", part3.name])
        run(["udevadm", "settle", "--timeout=15"])

        run(["mount", str(part2), str(storage)])
        storage_unmounted = False
        marker.unlink()
        state.unlink()
        sync_directory(storage)
        run(["sync"])
    finally:
        if storage_unmounted:
            run(["mount", str(part2), str(storage)])

    if request_reboot:
        result = run(["reboot", "-f"], check=False)
        raise ProvisioningError(
            "first-boot partition expansion completed; reboot did not terminate this process"
            if result.returncode == 0 else
            f"first-boot partition expansion completed; reboot failed ({result.returncode})"
        )
    return True


def main() -> int:
    try:
        provision()
        return 0
    except (OSError, UnicodeError, ProvisioningError, subprocess.SubprocessError) as error:
        print(f"KiddOS first-boot storage expansion failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
