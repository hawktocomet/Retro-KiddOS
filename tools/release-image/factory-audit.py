#!/usr/bin/env python3
"""Validate compact image assembly and capacity-based first-boot geometry."""

import argparse
import hashlib
from pathlib import Path
import stat
import struct
import subprocess


SECTOR = 512
P1 = (0x0C, 32768, 4_194_304)
P2 = (0x83, 4_227_072, 1_048_576)
PARTITIONS = [P1, P2]
P3_START = 6_324_224
MIN_GAMES_SECTORS = 2_097_152
MIN_CARD_SECTORS = P3_START + MIN_GAMES_SECTORS
MAX_MBR_SECTORS = 0xFFFFFFFF
IMAGE_BYTES = (P2[1] + P2[2]) * SECTOR
MIN_CARD_BYTES = MIN_CARD_SECTORS * SECTOR
CHUNK = 1024 * 1024
RESIZE_STATE = b"KIDDOS_EXPANDABLE_FACTORY_V1\n"


def card_layout(card_bytes):
    if not isinstance(card_bytes, int) or card_bytes % SECTOR:
        raise ValueError("SD capacity must be a whole number of 512-byte sectors")
    sectors = card_bytes // SECTOR
    if sectors < MIN_CARD_SECTORS:
        raise ValueError("SD card is too small for the KiddOS boot, STORAGE and GAMES minimums")
    if sectors > MAX_MBR_SECTORS:
        raise ValueError("SD card exceeds the supported DOS/MBR sector range")
    return {
        "card_sectors": sectors,
        "games_start": P3_START,
        "games_sectors": sectors - P3_START,
        "storage_start": P2[1],
        "storage_initial_sectors": P2[2],
        "storage_expanded_sectors": 2_064_385,
    }


def image_layout(path):
    if not stat.S_ISREG(path.lstat().st_mode):
        raise ValueError("Factory image must be a regular file")
    with path.open("rb") as stream:
        mbr = stream.read(SECTOR)
    if len(mbr) != SECTOR or mbr[510:] != b"\x55\xaa":
        raise ValueError("Missing MBR signature")
    entries = []
    for i in range(4):
        start = 446 + 16 * i
        entry = mbr[start:start + 16]
        kind, first, length = entry[4], *struct.unpack_from("<II", entry, 8)
        if i < 2:
            if entry[0] not in (0, 0x80) or not length:
                raise ValueError("Invalid MBR partition entry")
            entries.append((kind, first, length))
        elif entry != bytes(16):
            raise ValueError("Unexpected third or fourth partition in compact image")
    if entries != PARTITIONS or path.stat().st_size < IMAGE_BYTES:
        raise ValueError(f"Unexpected compact partition geometry: {entries}")
    return mbr


def compact(path, capacity=MIN_CARD_BYTES):
    image_layout(path)
    card_layout(capacity)
    if IMAGE_BYTES > capacity:
        raise ValueError("compact image exceeds the minimum supported card capacity")
    image_size = path.stat().st_size
    if image_size > IMAGE_BYTES:
        with path.open("r+b") as stream:
            stream.seek(IMAGE_BYTES)
            while block := stream.read(CHUNK):
                if block.strip(b"\0"):
                    raise ValueError("Nonzero bytes beyond declared partitions. Image was left intact.")
            stream.truncate(IMAGE_BYTES)
    print(f"Validated compact image: {IMAGE_BYTES} bytes; minimum supported card {MIN_CARD_BYTES} bytes")


def boot_prefix(image, stock):
    image_layout(image)
    with stock.open("rb") as expected, image.open("rb") as result:
        mbr = expected.read(SECTOR)
        if len(mbr) != SECTOR or mbr[510:] != b"\x55\xaa":
            raise ValueError("Stock pre-partition boot area lacks an MBR signature")
        expected.seek(SECTOR)
        result.seek(SECTOR)
        length = P1[1] * SECTOR - SECTOR
        expected_hash = hashlib.sha256()
        for _ in range(length // CHUNK):
            chunk = expected.read(CHUNK)
            if chunk != result.read(CHUNK):
                raise ValueError("Stock pre-partition boot area differs")
            expected_hash.update(chunk)
    print(f"Unmodified pre-partition boot area SHA-256: {expected_hash.hexdigest()}")


def debugfs(image, command):
    process = subprocess.run(
        ["debugfs", "-R", command, str(image)], check=True, text=True, capture_output=True
    )
    if any(line and not line.startswith("debugfs ") for line in process.stderr.splitlines()):
        raise ValueError(f"debugfs could not inspect {command}: {process.stderr.strip()}")
    return process.stdout


def directory_listing(image, path):
    entries = {}
    for line in debugfs(image, f"ls -p {path}").splitlines():
        if not line:
            continue
        fields = line.split("/")
        if len(fields) != 8 or not fields[1].isdigit() or not fields[2].isdigit():
            raise ValueError(f"Unrecognized debugfs listing for {path}")
        if fields[1] == "0":
            continue
        name = fields[5]
        if name in entries:
            raise ValueError(f"Duplicate directory entry in {path}")
        entries[name] = (int(fields[2], 8), int(fields[6] or "0"))
    return entries


def storage(image):
    if image.stat().st_size != P2[2] * SECTOR:
        raise ValueError("Unexpected initial STORAGE partition size")
    files = directory_listing(image, "/")
    if ".please_resize_me" not in files or ".kiddos-firstboot-resize-state" not in files:
        raise ValueError("Compact STORAGE lacks its first-boot expansion markers")
    if not stat.S_ISREG(files[".please_resize_me"][0]):
        raise ValueError("First-boot resize marker is not a regular file")
    if not stat.S_ISREG(files[".kiddos-firstboot-resize-state"][0]):
        raise ValueError("First-boot recovery state is not a regular file")
    if debugfs(image, "cat /.kiddos-firstboot-resize-state").encode() != RESIZE_STATE:
        raise ValueError("First-boot recovery state does not match the expandable-image protocol")
    if not stat.S_ISDIR(files.get("lost+found", (0, 0))[0]):
        raise ValueError("STORAGE lost+found directory is missing")
    print("Compact STORAGE inventory: KiddOS defaults plus checked first-boot markers")


def readback(image, device):
    image_layout(image)
    expected = hashlib.sha256()
    read = hashlib.sha256()
    with image.open("rb") as source, device.open("rb", buffering=0) as media:
        offset = 0
        while block := source.read(CHUNK):
            actual = media.read(len(block))
            if actual != block:
                raise ValueError(f"Read-back differs in the chunk starting at byte {offset}")
            offset += len(block)
            read.update(actual)
            expected.update(block)
    print(f"Verified {offset} bytes; image SHA-256 {expected.hexdigest()}; read-back SHA-256 {read.hexdigest()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    compact_parser = commands.add_parser("compact")
    compact_parser.add_argument("path", type=Path)
    compact_parser.add_argument("capacity", nargs="?", type=int, default=MIN_CARD_BYTES)
    prefix = commands.add_parser("boot-prefix")
    prefix.add_argument("path", type=Path)
    prefix.add_argument("stock", type=Path)
    audit = commands.add_parser("storage")
    audit.add_argument("path", type=Path)
    verify = commands.add_parser("readback")
    verify.add_argument("path", type=Path)
    verify.add_argument("device", type=Path)
    layout = commands.add_parser("layout")
    layout.add_argument("capacity", type=int, help="target SD-card capacity in bytes")
    args = parser.parse_args()
    try:
        if args.action == "compact":
            compact(args.path, args.capacity)
        elif args.action == "boot-prefix":
            boot_prefix(args.path, args.stock)
        elif args.action == "storage":
            storage(args.path)
        elif args.action == "readback":
            readback(args.path, args.device)
        else:
            print("\n".join(f"{key}={value}" for key, value in card_layout(args.capacity).items()))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
