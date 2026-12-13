#!/usr/bin/env python3
"""Validate factory geometry and fresh STORAGE without mounting an image."""
import argparse
import hashlib
from pathlib import Path
import stat
import struct
import subprocess

SECTOR = 512
PARTITIONS = [(0x0C, 32768, 4194304), (0x83, 4227072, 65536)]
IMAGE_BYTES = sum(PARTITIONS[-1][1:]) * SECTOR
CHUNK = 1024 * 1024
RESIZE_COMMAND = 'parted -s -a optimal -m ${DISK} resizepart 2 7GiB &>/dev/null'
GAMES_COMMAND = 'parted -s -a optimal -m ${DISK} mkpart primary ntfs ${GAMESSTART}MB 100% &>/dev/null'


def patch_resize(path):
    original = path.read_text(encoding="utf-8")
    if original.count(RESIZE_COMMAND) != 1 or original.count(GAMES_COMMAND) != 1:
        raise ValueError("Stock resize script does not match the audited V1.1.3 commands")
    resize_line = next(line for line in original.splitlines() if RESIZE_COMMAND in line)
    geometry = """    # 8 GB cards need room for a representative GAMES collection.
    STORAGEEND=7GiB
    card_sectors=$(cat "/sys/class/block/${DISK##*/}/size" 2>/dev/null) || card_sectors=0
    case "$card_sectors" in
      ''|*[!0-9]*) card_sectors=0 ;;
    esac
    if [ "$card_sectors" -ge 14680064 ] && [ "$card_sectors" -lt 16777216 ]; then
      STORAGEEND=3GiB
    fi
"""
    modified = original.replace(resize_line, geometry + resize_line.replace("7GiB", "${STORAGEEND}"))
    games_line = next(line for line in modified.splitlines() if GAMES_COMMAND in line)
    replacement = games_line.replace("${GAMESSTART}MB", "${GAMESSTART_WITH_UNIT}")
    geometry = """    GAMESSTART_WITH_UNIT=${GAMESSTART}MB
    if [ "$STORAGEEND" = 3GiB ]; then
      # 3 GiB plus a 16 MiB gap on a 512-byte-sector MMC device.
      GAMESSTART_WITH_UNIT=6324224s
    fi
"""
    path.write_text(modified.replace(games_line, geometry + replacement), encoding="utf-8")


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
            raise ValueError("Unexpected third or fourth partition")
    if entries != PARTITIONS or path.stat().st_size < IMAGE_BYTES:
        raise ValueError(f"Unexpected stock partition geometry: {entries}")
    return mbr


def compact(path, capacity):
    image_layout(path)
    if IMAGE_BYTES > capacity:
        raise ValueError("Factory partitions exceed target card capacity")
    image_size = path.stat().st_size
    if image_size == IMAGE_BYTES:
        return
    with path.open("r+b") as stream:
        stream.seek(IMAGE_BYTES)
        while block := stream.read(CHUNK):
            if block.strip(b"\0"):
                raise ValueError("Nonzero bytes beyond declared partitions. Image was left intact.")
        stream.truncate(IMAGE_BYTES)
    print(f"Removed {image_size - IMAGE_BYTES} zero padding bytes; retained {IMAGE_BYTES} bytes")


def boot_prefix(image, stock):
    image_layout(image)
    image_layout(stock)
    length = PARTITIONS[0][1] * SECTOR
    with image.open("rb") as result, stock.open("rb") as expected:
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
    if image.stat().st_size != PARTITIONS[1][2] * SECTOR:
        raise ValueError("Unexpected STORAGE partition size")
    files = directory_listing(image, "/")
    if set(files) != {".", "..", "lost+found", ".please_resize_me"}:
        raise ValueError(f"Fresh STORAGE has unexpected entries: {sorted(files)}")
    if not stat.S_ISREG(files[".please_resize_me"][0]):
        raise ValueError("First-boot resize marker is not a regular file")
    if not stat.S_ISDIR(files["lost+found"][0]) or set(directory_listing(image, "/lost+found")) != {".", ".."}:
        raise ValueError("STORAGE lost+found is not an empty directory")
    print("Fresh STORAGE inventory: resize marker and empty lost+found only")


def readback(image, device):
    image_layout(image)
    if image.stat().st_size != IMAGE_BYTES:
        raise ValueError("Use the compacted factory image")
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
    trim = commands.add_parser("compact")
    trim.add_argument("path", type=Path)
    trim.add_argument("capacity", type=int)
    prefix = commands.add_parser("boot-prefix")
    prefix.add_argument("path", type=Path)
    prefix.add_argument("stock", type=Path)
    audit = commands.add_parser("storage")
    audit.add_argument("path", type=Path)
    verify = commands.add_parser("readback")
    verify.add_argument("path", type=Path)
    verify.add_argument("device", type=Path)
    resize = commands.add_parser("patch-resize")
    resize.add_argument("path", type=Path)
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
            patch_resize(args.path)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
