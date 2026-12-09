#!/usr/bin/env python3
"""Write and verify the KiddOS image on an explicitly identified test card."""
import argparse
import fcntl
from hashlib import file_digest, sha256
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess

CARD_BYTES = 7_948_206_080
IMAGE_BYTES = CARD_BYTES
BLOCK = 4 * 1024 * 1024
COLUMNS = (
    "NAME,TYPE,SIZE,TRAN,SERIAL,MODEL,RO,RM,LOG-SEC,MOUNTPOINTS,"
    "FSTYPE,PTTYPE,PARTTYPE,START,SECTORS"
)
CANDIDATE_PARTITIONS = (
    (32768, 4194304, "0xc", "vfat"),
    (4227072, 2064385, "0x83", "ext4"),
    (6324224, 9199616, "0x7", "exfat"),
)


class WriteFailure(OSError):
    """The raw image write or flush did not complete."""


class VerificationFailure(OSError):
    """The full read-back did not match the requested image."""


def reader_kind(by_id: Path) -> str:
    if by_id.name.startswith("usb-"):
        return "usb"
    if by_id.name.startswith("mmc-"):
        return "mmc"
    raise ValueError("Use a stable usb- or mmc- /dev/disk/by-id target")


def candidate_layout(parts) -> bool:
    if len(parts) != len(CANDIDATE_PARTITIONS):
        return False
    for part, expected in zip(parts, CANDIDATE_PARTITIONS):
        start, sectors, part_type, filesystem = expected
        if (part.get("type") != "part" or part.get("start") != start or
                part.get("sectors") != sectors or
                (part.get("parttype") or "").lower() != part_type or
                (part.get("fstype") or "").lower() != filesystem or
                part.get("children")):
            return False
    return True


def select_card(devices, serial, path, kind, *, after_write=False):
    matches = [disk for disk in devices if
               disk["type"] == "disk" and
               (disk.get("tran") or "").lower() == kind and
               disk["size"] == CARD_BYTES and
               (disk.get("serial") or "").strip() == serial]
    if len(matches) != 1 or Path(matches[0]["name"]) != path:
        raise ValueError("Test card identity is unavailable or ambiguous")
    disk = matches[0]
    if (not serial.strip() or (disk.get("ro") or False) or
            not disk.get("rm") or disk.get("log-sec") != 512 or
            disk.get("pttype") != "dos" or
            (disk.get("model") or "").strip() != "SD/MMC"):
        raise ValueError("Card safety flags, reader type, or model do not match")
    parts = disk.get("children", [])
    if after_write:
        layout_ok = candidate_layout(parts)
    else:
        fresh_fat32 = (
            len(parts) == 1 and parts[0].get("type") == "part" and
            parts[0].get("fstype") == "vfat" and
            parts[0].get("parttype") == "0xc" and
            not parts[0].get("children")
        )
        layout_ok = fresh_fat32 or candidate_layout(parts)
    if not layout_ok:
        raise ValueError("Card partition layout does not match an allowed test-card state")
    if any(mount for item in (disk, *parts)
           for mount in item.get("mountpoints") or []):
        raise ValueError("The test card or one of its partitions is mounted or in use")
    return disk


def inspect(serial, path, kind, *, after_write=False):
    raw = subprocess.check_output([
        "lsblk", "--json", "--bytes", "--paths", "--output", COLUMNS
    ], text=True)
    return select_card(json.loads(raw)["blockdevices"], serial, path, kind,
                       after_write=after_write)


def safe_removal_status(kind, by_id, device_path, *, runner=subprocess.run):
    """Return (status, detail) without claiming manual removal is complete."""
    if kind == "mmc":
        return "OWNER_INTERVENTION", (
            "native SD reader has no supported power-off operation; the image "
            "is flushed, read back, and unmounted, but the owner must safely "
            "remove the identified card"
        )
    result = runner(
        ["udisksctl", "power-off", "--block-device", str(device_path)],
        capture_output=True, text=True, check=False,
    )
    if result.returncode == 0:
        return "COMPLETE", "UDisks confirmed the USB card power-off"
    detail = (result.stderr or result.stdout or "UDisks power-off failed").strip()
    return "OWNER_INTERVENTION", detail


def flash(image, expected, by_id, serial):
    if os.geteuid() != 0:
        raise ValueError("A Linux administrator must run the guarded raw writer")
    if (by_id.parent != Path("/dev/disk/by-id") or
            not by_id.is_symlink() or not serial.strip()):
        raise ValueError("Provide the verified /dev/disk/by-id link and card serial")
    kind = reader_kind(by_id)
    path = by_id.resolve(strict=True)
    if not stat.S_ISBLK(path.stat().st_mode):
        raise ValueError("The selected target is not a block device")
    with image.open("rb") as source:
        info = os.fstat(source.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_size != IMAGE_BYTES:
            raise ValueError("Use the full-size, geometry-matched factory image")
        if file_digest(source, "sha256").hexdigest() != expected:
            raise ValueError("Factory image checksum does not match the build manifest")
        source.seek(0)
        device = inspect(serial, path, kind)
        identity = path.stat().st_rdev
        descriptor = os.open(path, os.O_RDWR | os.O_EXCL | os.O_NOFOLLOW |
                             os.O_CLOEXEC)
        try:
            capacity = struct.unpack(
                "=Q", fcntl.ioctl(descriptor, 0x80081272, bytes(8))
            )[0]
            sector_size = struct.unpack(
                "=I", fcntl.ioctl(descriptor, 0x1268, bytes(4))
            )[0]
            current = inspect(serial, path, kind)
            if (identity != os.fstat(descriptor).st_rdev or
                    by_id.resolve(strict=True) != path or capacity != CARD_BYTES or
                    sector_size != 512 or current != device):
                raise ValueError("Card identity or layout changed before write")

            print(f"Writing {IMAGE_BYTES} bytes to the verified {kind} test card",
                  flush=True)
            written = sha256()
            left = IMAGE_BYTES
            try:
                while left:
                    block = source.read(min(BLOCK, left))
                    if not block:
                        raise OSError("Factory image changed during write")
                    left -= len(block)
                    written.update(block)
                    remaining = memoryview(block)
                    while remaining:
                        count = os.write(descriptor, remaining)
                        if count <= 0:
                            raise OSError("Raw device stopped accepting writes")
                        remaining = remaining[count:]
                os.fsync(descriptor)
                fcntl.ioctl(descriptor, 0x1261)  # BLKFLSBUF
            except OSError as error:
                raise WriteFailure(str(error)) from error

            print("Reading back the complete image", flush=True)
            verified = sha256()
            try:
                os.lseek(descriptor, 0, os.SEEK_SET)
                remaining = IMAGE_BYTES
                while remaining:
                    data = os.read(descriptor, min(BLOCK, remaining))
                    if not data:
                        raise OSError("Short raw read-back")
                    verified.update(data)
                    remaining -= len(data)
                if written.hexdigest() != expected or verified.hexdigest() != expected:
                    raise VerificationFailure("Full raw read-back SHA-256 mismatch")
            except VerificationFailure:
                raise
            except OSError as error:
                raise VerificationFailure(str(error)) from error
        finally:
            os.close(descriptor)

    if by_id.resolve(strict=True) != path or path.stat().st_rdev != identity:
        raise ValueError("Card identity changed after read-back; leave it connected")
    final = inspect(serial, path, kind, after_write=True)
    if final.get("size") != CARD_BYTES:
        raise VerificationFailure("Verified card capacity changed after writing")
    subprocess.run(["udevadm", "settle", "--timeout=10"], check=False)
    # Recheck after udev has published the written partition table.
    inspect(serial, path, kind, after_write=True)
    outcome, detail = safe_removal_status(kind, by_id, path)
    if outcome == "COMPLETE":
        print(f"VERIFIED_SAFE_REMOVAL_COMPLETE: SHA-256 {expected}; {detail}")
        return 0
    print(f"VERIFIED_SAFE_REMOVAL_REQUIRED: SHA-256 {expected}; {detail}")
    return 2


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("sha256")
    parser.add_argument("target_by_id", type=Path)
    parser.add_argument("verified_card_serial")
    args = parser.parse_args()
    if not re.fullmatch(r"[0-9a-fA-F]{64}", args.sha256):
        parser.error("Supply the image SHA-256 from the build manifest")
    try:
        result = flash(args.image, args.sha256.lower(), args.target_by_id,
                       args.verified_card_serial)
    except WriteFailure as error:
        parser.exit(1, f"WRITE_FAILURE: {error}\n")
    except VerificationFailure as error:
        parser.exit(1, f"VERIFICATION_FAILURE: {error}\n")
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"PROVISIONING_NOT_STARTED_OR_INCOMPLETE: {error}\n")
    return result


if __name__ == "__main__":
    raise SystemExit(main())
