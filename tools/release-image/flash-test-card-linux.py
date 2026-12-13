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

SECTOR = 512
IMAGE_BYTES = (4_227_072 + 1_048_576) * SECTOR
MIN_CARD_BYTES = (6_324_224 + 2_097_152) * SECTOR
MAX_CARD_BYTES = 0xFFFFFFFF * SECTOR
BLOCK = 4 * 1024 * 1024
UDEV_SET_PROPERTIES = {"DEVLINKS", "TAGS", "CURRENT_TAGS"}
COLUMNS = (
    "NAME,TYPE,SIZE,TRAN,SERIAL,MODEL,RO,RM,LOG-SEC,MOUNTPOINTS,"
    "FSTYPE,PTTYPE,PARTTYPE,START"
)
CANDIDATE_PARTITIONS = (
    (32768, 4194304, "0xc", "vfat"),
    (4227072, 1048576, "0x83", "ext4"),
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


def canonicalize_udev_properties(properties):
    properties = dict(properties)
    # udevadm may emit set-valued properties in a different order on
    # successive reads. Keep their meaning while making identity snapshots
    # deterministic; additions/removals still compare as real changes.
    for key in UDEV_SET_PROPERTIES:
        if key in properties:
            properties[key] = " ".join(sorted(set(properties[key].split())))
    return properties


def candidate_layout(parts) -> bool:
    if len(parts) != len(CANDIDATE_PARTITIONS):
        return False
    for part, expected in zip(parts, CANDIDATE_PARTITIONS):
        start, sectors, part_type, filesystem = expected
        try:
            logical_sector = int(part["log-sec"])
            size_bytes = int(part["size"])
        except (KeyError, TypeError, ValueError):
            return False
        if (logical_sector != 512 or size_bytes % logical_sector != 0 or
                part.get("type") != "part" or part.get("start") != start or
                size_bytes // logical_sector != sectors or
                (part.get("parttype") or "").lower() != part_type or
                (part.get("fstype") or "").lower() != filesystem or
                part.get("children")):
            return False
    return True


def reader_metadata(path, *, property_reader=None):
    """Read transport identity from sysfs and udev, independent of lsblk flags."""
    class_path = Path("/sys/class/block") / path.name
    block_path = class_path.resolve(strict=True)
    device_path = (class_path / "device").resolve(strict=True)

    def read_attr(base, name):
        try:
            return (base / name).read_text().strip()
        except (FileNotFoundError, OSError):
            return ""

    if property_reader is None:
        output = subprocess.check_output(
            ["udevadm", "info", "--query=property", "--name", str(path)],
            text=True,
        )
        properties = dict(
            line.split("=", 1) for line in output.splitlines() if "=" in line
        )
    else:
        properties = property_reader(path)
    properties = canonicalize_udev_properties(properties)
    return {
        "sysfs_block_path": str(block_path),
        "sysfs_device_path": str(device_path),
        "sysfs_type": read_attr(device_path, "type"),
        "sysfs_removable": read_attr(class_path, "removable"),
        "sysfs_device_removable": read_attr(device_path, "removable"),
        "sysfs_serial": read_attr(device_path, "serial"),
        "sysfs_name": read_attr(device_path, "name"),
        "udev": properties,
    }


def validate_reader(kind, by_id, path, serial, disk, metadata):
    properties = metadata["udev"]
    if kind == "mmc":
        device_parts = Path(metadata["sysfs_device_path"]).parts
        if (not by_id.name.startswith("mmc-") or
                metadata["sysfs_type"] not in {"SD", "MMC"} or
                "mmc_host" not in device_parts or
                metadata["sysfs_device_removable"] != "removable" or
                not metadata["sysfs_name"] or
                metadata["sysfs_serial"] != serial or
                by_id.name != f"mmc-{metadata['sysfs_name']}_{serial}" or
                properties.get("MMC_TYPE") != metadata["sysfs_type"] or
                properties.get("ID_SERIAL") != serial or
                properties.get("ID_NAME") != metadata["sysfs_name"] or
                properties.get("ID_DRIVE_FLASH_SD") != "1" or
                properties.get("ID_DRIVE_MEDIA_FLASH_SD") != "1" or
                disk.get("rm") is not False or
                (disk.get("model") or "").strip()):
            raise ValueError("Native MMC sysfs, udev, or stable ID does not match")
    elif kind == "usb":
        block_parts = Path(metadata["sysfs_block_path"]).parts
        usb_ancestor = any(re.fullmatch(r"usb\d+", part) for part in block_parts)
        udev_serials = {properties.get("ID_SERIAL", ""),
                        properties.get("ID_SERIAL_SHORT", "")}
        if (not by_id.name.startswith("usb-") or not usb_ancestor or
                metadata["sysfs_removable"] != "1" or
                properties.get("ID_BUS") != "usb" or serial not in udev_serials or
                disk.get("rm") is not True or
                (disk.get("model") or "").strip() != "SD/MMC"):
            raise ValueError("USB reader sysfs, udev, or removable flags do not match")
    else:
        raise ValueError("Unsupported test-card reader transport")


def verify_by_id_link(by_id, path):
    if (by_id.parent != Path("/dev/disk/by-id") or
            not by_id.is_symlink() or by_id.resolve(strict=True) != path):
        raise ValueError("Stable target must resolve under /dev/disk/by-id to the selected device")


def select_card(devices, serial, path, kind, *, by_id=None, metadata=None,
                after_write=False):
    if by_id is None or metadata is None:
        raise ValueError("Reader sysfs/udev metadata and stable by-id path are required")
    matches = [disk for disk in devices if
               disk["type"] == "disk" and
               (disk.get("tran") or "").lower() == kind and
               MIN_CARD_BYTES <= disk["size"] <= MAX_CARD_BYTES and
               disk["size"] % SECTOR == 0 and
               (disk.get("serial") or "").strip() == serial]
    if len(matches) != 1 or Path(matches[0]["name"]) != path:
        raise ValueError("Test card identity is unavailable or ambiguous")
    disk = matches[0]
    if (not serial.strip() or disk.get("ro") is not False or
            disk.get("log-sec") != 512 or disk.get("pttype") != "dos"):
        raise ValueError("Card read-only, sector-size, or partition-table flags do not match")
    if by_id.parent != Path("/dev/disk/by-id"):
        raise ValueError("Stable target must be under /dev/disk/by-id")
    validate_reader(kind, by_id, path, serial, disk, metadata)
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


def inspect(serial, path, kind, by_id, *, after_write=False):
    verify_by_id_link(by_id, path)
    raw = subprocess.check_output([
        "lsblk", "--json", "--bytes", "--paths", "--output", COLUMNS
    ], text=True)
    metadata = reader_metadata(path)
    disk = select_card(json.loads(raw)["blockdevices"], serial, path, kind,
                       by_id=by_id, metadata=metadata,
                       after_write=after_write)
    return disk, metadata


def verify_image(image, expected):
    with image.open("rb") as source:
        info = os.fstat(source.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_size != IMAGE_BYTES:
            raise ValueError("Use the compact expandable KiddOS factory image")
        if file_digest(source, "sha256").hexdigest() != expected:
            raise ValueError("Factory image checksum does not match the build manifest")


def value_differences(expected, observed, field):
    """Return path-specific expected/observed diagnostics for unequal values."""
    if isinstance(expected, dict) and isinstance(observed, dict):
        differences = []
        for key in sorted(set(expected) | set(observed)):
            child = f"{field}.{key}"
            if key not in expected:
                differences.append(f"{child}: expected=<missing>; observed={observed[key]!r}")
            elif key not in observed:
                differences.append(f"{child}: expected={expected[key]!r}; observed=<missing>")
            else:
                differences.extend(value_differences(expected[key], observed[key], child))
        return differences
    if isinstance(expected, list) and isinstance(observed, list):
        differences = []
        if len(expected) != len(observed):
            differences.append(
                f"{field}.length: expected={len(expected)!r}; observed={len(observed)!r}")
        for index, (expected_item, observed_item) in enumerate(zip(expected, observed)):
            differences.extend(value_differences(
                expected_item, observed_item, f"{field}[{index}]"))
        return differences
    if expected != observed:
        return [f"{field}: expected={expected!r}; observed={observed!r}"]
    return []


def device_state_differences(identity, descriptor_identity, by_id_path,
                             observed_by_id_path, capacity, sector_size, device,
                             current, metadata, current_metadata):
    differences = []
    checks = (
        ("block device identity (st_rdev)", identity, descriptor_identity),
        ("stable by-id resolved path", str(by_id_path), str(observed_by_id_path)),
        ("device capacity bytes", device.get("size"), capacity),
        ("logical sector size bytes (lsblk)", device.get("log-sec"), sector_size),
        ("logical sector size bytes (required)", 512, sector_size),
    )
    for field, expected, observed in checks:
        differences.extend(value_differences(expected, observed, field))
    if not MIN_CARD_BYTES <= capacity <= MAX_CARD_BYTES:
        differences.append(
            f"device capacity bytes: expected range={MIN_CARD_BYTES}..{MAX_CARD_BYTES}; observed={capacity}"
        )
    differences.extend(value_differences(device, current, "lsblk"))
    differences.extend(value_differences(metadata, current_metadata,
                                         "sysfs/udev"))
    return differences


def preflight(image, expected, by_id, serial):
    """Perform every pre-write identity/geometry check without opening writable."""
    if (by_id.parent != Path("/dev/disk/by-id") or
            not by_id.is_symlink() or not serial.strip()):
        raise ValueError("Provide the verified /dev/disk/by-id link and card serial")
    verify_image(image, expected)
    kind = reader_kind(by_id)
    path = by_id.resolve(strict=True)
    if not stat.S_ISBLK(path.stat().st_mode):
        raise ValueError("The selected target is not a block device")
    device, metadata = inspect(serial, path, kind, by_id)
    identity = path.stat().st_rdev
    descriptor = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC)
    try:
        capacity = struct.unpack(
            "=Q", fcntl.ioctl(descriptor, 0x80081272, bytes(8))
        )[0]
        sector_size = struct.unpack(
            "=I", fcntl.ioctl(descriptor, 0x1268, bytes(4))
        )[0]
        current, current_metadata = inspect(serial, path, kind, by_id)
        differences = device_state_differences(
            identity, os.fstat(descriptor).st_rdev, path,
            by_id.resolve(strict=True), capacity, sector_size, device,
            current, metadata, current_metadata,
        )
        if differences:
            raise ValueError("Card identity or layout changed during preflight:\n  - " +
                             "\n  - ".join(differences))
    finally:
        os.close(descriptor)
    print(f"PREFLIGHT_OK: {kind} test card {path}; image SHA-256 {expected}; "
          "all checks passed; no writes performed")
    return 0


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
            raise ValueError("Use the compact expandable KiddOS factory image")
        if file_digest(source, "sha256").hexdigest() != expected:
            raise ValueError("Factory image checksum does not match the build manifest")
        source.seek(0)
        device, metadata = inspect(serial, path, kind, by_id)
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
            current, current_metadata = inspect(serial, path, kind, by_id)
            differences = device_state_differences(
                identity, os.fstat(descriptor).st_rdev, path,
                by_id.resolve(strict=True), capacity, sector_size, device,
                current, metadata, current_metadata,
            )
            if differences:
                raise ValueError("Card identity or layout changed before write:\n  - " +
                                 "\n  - ".join(differences))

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

    post_write_identity_differences = []
    post_write_identity_differences.extend(value_differences(
        str(path), str(by_id.resolve(strict=True)), "stable by-id resolved path"))
    post_write_identity_differences.extend(value_differences(
        identity, path.stat().st_rdev, "block device identity (st_rdev)"))
    if post_write_identity_differences:
        raise ValueError("Card identity changed after read-back; leave it connected:\n  - " +
                         "\n  - ".join(post_write_identity_differences))
    final, _ = inspect(serial, path, kind, by_id, after_write=True)
    capacity_differences = value_differences(
        device.get("size"), final.get("size"), "verified card capacity bytes")
    if capacity_differences:
        raise VerificationFailure("Verified card capacity changed after writing:\n  - " +
                                  "\n  - ".join(capacity_differences))
    subprocess.run(["udevadm", "settle", "--timeout=10"], check=False)
    # Recheck after udev has published the written partition table.
    inspect(serial, path, kind, by_id, after_write=True)
    outcome, detail = safe_removal_status(kind, by_id, path)
    if outcome == "COMPLETE":
        print(f"VERIFIED_SAFE_REMOVAL_COMPLETE: SHA-256 {expected}; {detail}")
        return 0
    print(f"VERIFIED_SAFE_REMOVAL_REQUIRED: SHA-256 {expected}; {detail}")
    return 2


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preflight", action="store_true",
                        help="validate the image and selected card read-only; do not write")
    parser.add_argument("image", type=Path)
    parser.add_argument("sha256")
    parser.add_argument("target_by_id", type=Path)
    parser.add_argument("verified_card_serial")
    args = parser.parse_args()
    if not re.fullmatch(r"[0-9a-fA-F]{64}", args.sha256):
        parser.error("Supply the image SHA-256 from the build manifest")
    try:
        operation = preflight if args.preflight else flash
        result = operation(args.image, args.sha256.lower(), args.target_by_id,
                           args.verified_card_serial)
    except WriteFailure as error:
        parser.exit(1, f"WRITE_FAILURE: {error}\n")
    except VerificationFailure as error:
        parser.exit(1, f"VERIFICATION_FAILURE: {error}\n")
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        label = "PREFLIGHT_FAILED" if args.preflight else "PROVISIONING_NOT_STARTED_OR_INCOMPLETE"
        parser.exit(1, f"{label}: {error}\n")
    return result


if __name__ == "__main__":
    raise SystemExit(main())
