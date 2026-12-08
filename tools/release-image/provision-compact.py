#!/usr/bin/env python3
"""Provision a blank removable KiddOS card, or a marked sparse virtual disk."""

from __future__ import annotations

import argparse
import errno
import gzip
from hashlib import sha256
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import stat
import struct
import subprocess
import sys

from artifact_policy import BuildScratch, preflight

ROOT = Path(__file__).resolve().parents[2]
SECTOR = 512
P1_START, P1_SIZE = 32_768, 4_194_304
P2_START, P2_SIZE = 4_227_072, 2_064_385
P3_START, P3_MIN_SIZE = 6_324_224, 9_199_616
P1_UUID = "1212-3801"
P2_UUID = "66a1cba6-bd6c-4d85-8545-c508246ae2ee"
P3_GUID = "2d5d765b-f0b0-4b5d-8e49-2dd77c6d5e5f"
DISK_ID = "0xc2d0771b"
MIN_CARD_BYTES = (P3_START + P3_MIN_SIZE) * SECTOR
VIRTUAL_ROOT = ROOT / "build/compact-test"
VIRTUAL_MARKER = ".kiddos-virtual-test.json"
CHUNK = 1024 * 1024
LSBLK_COLUMNS = "PATH,TYPE,SIZE,MODEL,SERIAL,WWN,TRAN,RM,RO,MOUNTPOINTS,PARTN,START,FSTYPE,LABEL,UUID,PARTUUID"

AUDIT_SPEC = importlib.util.spec_from_file_location(
    "kiddos_exfat_audit", Path(__file__).with_name("exfat-audit.py")
)
assert AUDIT_SPEC and AUDIT_SPEC.loader
AUDIT = importlib.util.module_from_spec(AUDIT_SPEC)
AUDIT_SPEC.loader.exec_module(AUDIT)


def digest_file(path: Path) -> str:
    value = sha256()
    with Path(path).open("rb", buffering=0) as stream:
        while block := stream.read(4 * CHUNK):
            value.update(block)
    return value.hexdigest()


def write_all(fd: int, data: bytes, offset: int) -> None:
    view = memoryview(data)
    while view:
        amount = os.pwrite(fd, view, offset)
        if amount <= 0:
            raise OSError("Target write made no progress")
        view = view[amount:]
        offset += amount


def write_gzip_sparse(source: Path, fd: int, offset: int, length: int,
                      expected_hash: str) -> tuple[int, list[tuple[int, int, str]]]:
    value = sha256()
    done = written = 0
    ranges = []
    with gzip.open(source, "rb") as stream:
        while done < length:
            block = stream.read(min(CHUNK, length - done))
            if not block:
                raise ValueError("Compact component ended before its manifest size")
            value.update(block)
            if any(block):
                write_all(fd, block, offset + done)
                written += len(block)
                ranges.append((offset + done, len(block), sha256(block).hexdigest()))
            done += len(block)
    if value.hexdigest() != expected_hash:
        raise ValueError("Compact component SHA-256 does not match its manifest")
    return written, ranges


def verify_written_ranges(fd: int, ranges: list[tuple[int, int, str]]) -> None:
    for offset, length, expected in ranges:
        block = os.pread(fd, length, offset)
        if len(block) != length or sha256(block).hexdigest() != expected:
            raise ValueError(f"Target data did not verify at byte offset {offset}")


def extract_ranges(fd: int, source_offset: int, total_length: int, target: Path,
                  ranges: list[tuple[int, int]]) -> None:
    with target.open("xb", buffering=0) as output:
        output.truncate(total_length)
        for relative, length in ranges:
            block = os.pread(fd, length, source_offset + relative)
            if len(block) != length:
                raise ValueError("Short target read during sparse partition verification")
            output.seek(relative)
            output.write(block)
        output.flush()
        os.fsync(output.fileno())


def data_extents(fd: int, length: int):
    """Yield allocated source ranges, avoiding linear scans of sparse capacity."""
    if not hasattr(os, "SEEK_DATA") or not hasattr(os, "SEEK_HOLE"):
        yield 0, length
        return
    cursor = 0
    while cursor < length:
        try:
            start = os.lseek(fd, cursor, os.SEEK_DATA)
        except OSError as error:
            if error.errno == errno.ENXIO:
                return
            if error.errno in {errno.EINVAL, errno.ENOTSUP, errno.EOPNOTSUPP}:
                yield 0, length
                return
            raise
        end = min(os.lseek(fd, start, os.SEEK_HOLE), length)
        if end <= start:
            raise OSError("Sparse extent query did not advance")
        yield start, end
        cursor = end


def hash_fat_file(target: Path, relative: str, mtools_config: Path) -> str:
    environment = dict(os.environ, MTOOLSRC=str(mtools_config))
    process = subprocess.Popen(["mcopy", f"a:{relative}", "-"], stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, env=environment)
    assert process.stdout
    value = sha256()
    while block := process.stdout.read(4 * CHUNK):
        value.update(block)
    error = process.stderr.read() if process.stderr else b""
    status = process.wait()
    if status:
        raise ValueError(f"FAT read-back failed for {relative}: {error.decode(errors='replace')[-300:]}")
    return value.hexdigest()


def verify_bundle(folder: Path) -> dict:
    folder = Path(folder).resolve(strict=True)
    manifest_path = folder / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if (manifest.get("format") != "KIDDOS_COMPACT_FACTORY_V1"
            or manifest.get("status") != "host-virtual-validation-candidate; physical-acceptance-pending"):
        raise ValueError("Compact artifact status or format is not recognized")
    recorded = {}
    for line in (folder / "SHA256SUMS").read_text(encoding="ascii").splitlines():
        expected, name = line.split("  ", 1)
        if Path(name).name != name:
            raise ValueError("Unsafe artifact checksum entry")
        recorded[name] = expected
    for name, expected in recorded.items():
        if digest_file(folder / name) != expected:
            raise ValueError(f"Artifact checksum mismatch: {name}")
    for name in ("compact-os.img.gz", "games-template.exfat.gz", "manifest.json"):
        if name not in recorded:
            raise ValueError(f"Missing artifact checksum: {name}")
    geometry = manifest["geometry"]
    expected_geometry = (SECTOR, DISK_ID, P1_START, P1_SIZE, P1_UUID,
                         P2_START, P2_SIZE, P2_UUID, P3_START, P3_MIN_SIZE, P3_GUID)
    actual_geometry = (geometry.get("sector_bytes"), geometry.get("mbr_disk_identifier"),
                       geometry.get("p1_start"), geometry.get("p1_sectors"), geometry.get("p1_uuid"),
                       geometry.get("p2_start"), geometry.get("p2_sectors"), geometry.get("p2_uuid"),
                       geometry.get("p3_start"), geometry.get("p3_template_sectors"),
                       geometry.get("p3_volume_guid"))
    if actual_geometry != expected_geometry:
        raise ValueError("Artifact partition geometry differs from the verified factory baseline")
    if not isinstance(manifest.get("runtime_inventory"), dict):
        raise ValueError("Portable runtime inventory is missing from the compact manifest")
    return manifest


def create_virtual_disk(path: Path, size: int) -> None:
    path = Path(path).absolute()
    if path.parent != VIRTUAL_ROOT.absolute() or path.suffix != ".img":
        raise ValueError(f"Virtual disks must be created directly under {VIRTUAL_ROOT}")
    if size < MIN_CARD_BYTES or size % SECTOR:
        raise ValueError(f"Virtual capacity must be sector-aligned and at least {MIN_CARD_BYTES:,} bytes")
    VIRTUAL_ROOT.mkdir(parents=True, exist_ok=True)
    marker_path = VIRTUAL_ROOT / VIRTUAL_MARKER
    if marker_path.exists():
        marker = json.loads(marker_path.read_text(encoding="utf-8"))
        if marker.get("purpose") != "KiddOS compact provisioning virtual tests" or marker.get("version") != 1:
            raise ValueError("Virtual test directory marker is not recognized")
    else:
        marker_path.write_text(json.dumps({"version": 1,
            "purpose": "KiddOS compact provisioning virtual tests"}, indent=2) + "\n")
    with path.open("xb") as stream:
        stream.truncate(size)


def regular_target(path: Path) -> int:
    path = Path(path).resolve(strict=True)
    if not path.is_relative_to(VIRTUAL_ROOT.resolve(strict=True)):
        raise ValueError("Regular-file targets are restricted to build/compact-test")
    marker = json.loads((VIRTUAL_ROOT / VIRTUAL_MARKER).read_text(encoding="utf-8"))
    info = path.lstat()
    if (marker.get("version") != 1
            or marker.get("purpose") != "KiddOS compact provisioning virtual tests"
            or not stat.S_ISREG(info.st_mode)):
        raise ValueError("Virtual target is not a marked regular file")
    return info.st_size


def all_mountpoints(entry):
    result = []
    for item in entry.get("mountpoints") or []:
        if item:
            result.append(item)
    for child in entry.get("children", []):
        result.extend(all_mountpoints(child))
    return result


def whole_disk_inventory(device: Path) -> dict:
    result = subprocess.run(["lsblk", "--json", "--bytes", "--paths", "--tree", "--output",
                             LSBLK_COLUMNS, str(device)], check=True, capture_output=True,
                            text=True, timeout=15)
    roots = json.loads(result.stdout).get("blockdevices", [])
    if len(roots) != 1 or roots[0].get("type") != "disk":
        raise ValueError("Select one whole removable disk, not a partition")
    return roots[0]


def protected_system_sources(selected: Path) -> bool:
    sources = set()
    for mount in ("/", "/boot", "/efi"):
        result = subprocess.run(["findmnt", "--noheadings", "--output", "SOURCE", "--target", mount],
                                capture_output=True, text=True, timeout=10)
        source = result.stdout.strip().split("[", 1)[0]
        if result.returncode == 0 and source.startswith("/dev/"):
            sources.add(source)
    swap = subprocess.run(["swapon", "--noheadings", "--raw", "--output", "NAME"],
                          capture_output=True, text=True, timeout=10)
    sources.update(line.strip() for line in swap.stdout.splitlines() if line.strip().startswith("/dev/"))
    selected_real = selected.resolve()
    for source in sources:
        ancestors = subprocess.run(["lsblk", "--inverse", "--noheadings", "--raw", "--output", "PATH", source],
                                   capture_output=True, text=True, timeout=10)
        candidates = [source, *ancestors.stdout.splitlines()]
        if any(Path(candidate).exists() and Path(candidate).resolve() == selected_real
               for candidate in candidates):
            return True
    return False


def _parse_sd_serial(value: str) -> int | None:
    text = str(value).strip().casefold()
    if text.startswith("0x"):
        text = text[2:]
    if not re.fullmatch(r"[0-9a-f]{8}", text):
        return None
    return int(text, 16)


def native_sd_identity(path: Path, device: Path, inventory: dict,
                       *, sysfs_root: Path = Path("/sys")) -> str:
    """Require sysfs SD type, complete CID, and mutually consistent IDs."""
    if not re.fullmatch(r"mmcblk\d+", device.name):
        raise ValueError("Native SD target is not a whole MMC block device")
    attributes = sysfs_root / "class/block" / device.name / "device"
    try:
        card_type = (attributes / "type").read_text(encoding="ascii").strip().upper()
        card_name = (attributes / "name").read_text(encoding="ascii").strip()
        cid_text = (attributes / "cid").read_text(encoding="ascii").strip().casefold()
        sysfs_serial = _parse_sd_serial((attributes / "serial").read_text(encoding="ascii"))
    except (OSError, UnicodeError) as error:
        raise ValueError("Native MMC target lacks readable SD hardware identity in sysfs") from error
    if card_type != "SD":
        raise ValueError("Native MMC target is not positively identified as an SD card; embedded eMMC is rejected")
    if (not re.fullmatch(r"[A-Za-z0-9._-]{1,32}", card_name)
            or not re.fullmatch(r"[0-9a-f]{32}", cid_text)):
        raise ValueError("Native SD target has a missing or malformed hardware CID/name")
    cid = bytes.fromhex(cid_text)
    if cid in (bytes(16), bytes([0xff]) * 16) or not cid[15] & 1:
        raise ValueError("Native SD target has an invalid hardware CID")
    try:
        cid_name = cid[3:8].decode("ascii").rstrip(" \x00")
    except UnicodeDecodeError as error:
        raise ValueError("Native SD target CID has an invalid product name") from error
    cid_serial = int.from_bytes(cid[9:13], "big")
    if cid_name != card_name or not cid_serial or cid_serial == 0xffffffff:
        raise ValueError("Native SD target CID does not contain a valid matching name and serial")
    if sysfs_serial != cid_serial or _parse_sd_serial(inventory.get("serial") or "") != cid_serial:
        raise ValueError("Native SD target lsblk, sysfs, and CID serial identities do not match")
    wwn = str(inventory.get("wwn") or "").strip().casefold().removeprefix("0x")
    if wwn and wwn not in {f"{cid_serial:08x}", cid_text}:
        raise ValueError("Native SD target WWN conflicts with its CID serial")
    stable_name = f"mmc-{card_name}_0x{cid_serial:08x}"
    if path.name.casefold() != stable_name.casefold():
        raise ValueError("Native SD by-id path does not match its sysfs name and CID serial")
    return stable_name


def target_identity(path: Path, device: Path, inventory: dict,
                    *, sysfs_root: Path = Path("/sys")) -> str:
    transport = str(inventory.get("tran") or "").casefold()
    removable = inventory.get("rm") is True or inventory.get("rm") == 1 or (
        isinstance(inventory.get("rm"), str) and inventory["rm"].casefold() in {"1", "true"})
    if transport == "usb" or (transport == "sd" and removable):
        if not removable:
            raise ValueError("Selected USB/SD device is not reported as removable")
        identity = str(inventory.get("wwn") or inventory.get("serial") or "").strip()
        if not identity:
            raise ValueError("A stable WWN or serial is required for destructive provisioning")
        return identity
    if transport in {"mmc", "sd"}:
        return native_sd_identity(path, device, inventory, sysfs_root=sysfs_root)
    raise ValueError("Selected device is not reported as removable USB/MMC/SD storage")


def validate_blank_removable(path: Path) -> tuple[Path, int, str]:
    if path.parent != Path("/dev/disk/by-id") or not path.is_symlink():
        raise ValueError("Production target must be an explicit /dev/disk/by-id whole-disk link")
    device = path.resolve(strict=True)
    info = device.stat()
    if not stat.S_ISBLK(info.st_mode):
        raise ValueError("Production target is not a block device")
    inventory = whole_disk_inventory(device)
    identity = target_identity(path, device, inventory)
    if inventory.get("ro") or all_mountpoints(inventory):
        raise ValueError("Every target partition must be writable and unmounted")
    if protected_system_sources(device):
        raise ValueError("The selected disk contains a system, boot, or active swap volume")
    size = int(inventory.get("size") or 0)
    if size < MIN_CARD_BYTES or size % SECTOR:
        raise ValueError("Target capacity is too small or not aligned to 512-byte sectors")
    sector_size = int(subprocess.check_output(["blockdev", "--getss", str(device)], text=True).strip())
    if sector_size != SECTOR:
        raise ValueError("Only 512-byte logical-sector devices are supported")
    probe = subprocess.run(["wipefs", "--noheadings", "--output", "TYPE", str(device)],
                           capture_output=True, text=True, timeout=10)
    if probe.returncode != 0 or probe.stdout.strip():
        raise ValueError("Provisioning requires a blank card with no recognized partition or filesystem signatures")
    return device, size, identity


def make_final_mbr(fd: int, p3_sectors: int) -> bytes:
    sector = bytearray(os.pread(fd, SECTOR, 0))
    if len(sector) != SECTOR or sector[510:512] != b"\x55\xaa":
        raise ValueError("Compact OS component has no valid MBR")
    disk_id = f"0x{struct.unpack_from('<I', sector, 440)[0]:08x}"
    if disk_id != DISK_ID:
        raise ValueError("Compact OS component MBR identifier changed")
    expected = ((P1_START, P1_SIZE, 0x0C), (P2_START, P2_SIZE, 0x83))
    for index, (start, size, kind) in enumerate(expected):
        entry = sector[446 + index * 16:462 + index * 16]
        if (struct.unpack_from("<I", entry, 8)[0], struct.unpack_from("<I", entry, 12)[0], entry[4]) != (start, size, kind):
            raise ValueError("Compact OS partition geometry changed")
    if not P3_MIN_SIZE <= p3_sectors <= 0xFFFFFFFF:
        raise ValueError("GAMES partition capacity is outside the supported MBR range")
    entry = bytearray(16)
    entry[1:4] = b"\xfe\xff\xff"
    entry[4] = 0x07
    entry[5:8] = b"\xfe\xff\xff"
    struct.pack_into("<II", entry, 8, P3_START, p3_sectors)
    sector[446 + 2 * 16:446 + 3 * 16] = entry
    return bytes(sector)


def audit_games(path: Path, inventory: dict, *, run_fsck=True) -> dict:
    inventory_file = path.with_suffix(".inventory.json")
    inventory_file.write_text(json.dumps(inventory, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if run_fsck:
        subprocess.run(["fsck.exfat", "-n", str(path)], check=True, capture_output=True, text=True)
    audit = AUDIT.ExfatAudit(path)
    try:
        result = audit.audit(inventory_file)
    finally:
        audit.close()
        inventory_file.unlink(missing_ok=True)
    if (result["label"], result["volume_guid"]) != ("GAMES", P3_GUID):
        raise ValueError("GAMES filesystem identity differs from the accepted baseline")
    return result


def provision(target: Path, artifact_dir: Path, *, virtual: bool,
              confirmation: str | None, apply: bool) -> dict:
    manifest = verify_bundle(artifact_dir)
    if virtual:
        size = regular_target(target)
        device = Path(target).resolve(strict=True)
        identity = f"VIRTUAL TEST {device.name}"
        fd = None
    else:
        device, size, identity = validate_blank_removable(Path(target).absolute())
        fd = None
    try:
        if size < MIN_CARD_BYTES or size % SECTOR:
            raise ValueError("Target capacity is too small or not sector-aligned")
        p3_sectors = size // SECTOR - P3_START
        summary = {"target": str(target), "stable_identity": identity,
                   "capacity_bytes": size, "games_sectors": p3_sectors,
                   "expected_minimum_card_bytes": MIN_CARD_BYTES,
                   "estimated_base_host_writes": manifest["host_write_estimate"]["base_total_bytes"]}
        if not apply:
            print(json.dumps(summary, indent=2))
            return summary
        required_confirmation = identity if virtual else f"KIDDOS PROVISION {identity}"
        if confirmation != required_confirmation:
            raise ValueError(f"Destructive confirmation must exactly equal: {required_confirmation}")
        if not virtual and os.geteuid() != 0:
            raise PermissionError("Run this specific provisioning command with administrative privileges")
        if virtual:
            fd = os.open(device, os.O_RDWR)
        else:
            current_device, current_size, current_identity = validate_blank_removable(Path(target).absolute())
            if (current_size, current_identity) != (size, identity):
                raise ValueError("Target identity or capacity changed after confirmation. Start again.")
            device = current_device
            fd = os.open(device, os.O_RDWR | getattr(os, "O_SYNC", 0))
        assert fd is not None
        preflight(ROOT, 15 * 1024**3)
        scratch = BuildScratch("compact-provision", reserve_bytes=15 * 1024**3)
        try:
            core = manifest["components"]["compact_os"]
            games = manifest["components"]["games_template"]
            core_path = Path(artifact_dir) / "compact-os.img.gz"
            games_path = Path(artifact_dir) / "games-template.exfat.gz"
            core_written, core_ranges = write_gzip_sparse(
                core_path, fd, 0, core["bytes"], core["sha256"])
            os.fsync(fd)
            verify_written_ranges(fd, core_ranges)
            final_mbr = make_final_mbr(fd, p3_sectors)
            games_file = scratch.path / "games-template.exfat"
            value = sha256()
            with gzip.open(games_path, "rb") as source, games_file.open("xb", buffering=0) as output:
                output.truncate(games["bytes"])
                done = 0
                while done < games["bytes"]:
                    block = source.read(min(CHUNK, games["bytes"] - done))
                    if not block:
                        raise ValueError("GAMES template ended before its manifest size")
                    value.update(block)
                    if any(block):
                        output.write(block)
                    else:
                        output.seek(len(block), os.SEEK_CUR)
                    done += len(block)
                output.flush()
                os.fsync(output.fileno())
            if value.hexdigest() != games["sha256"]:
                raise ValueError("GAMES template SHA-256 does not match its manifest")
            with games_file.open("r+b") as resized:
                resized.truncate(p3_sectors * SECTOR)
                resized.flush()
                os.fsync(resized.fileno())
            if p3_sectors > P3_MIN_SIZE:
                resizer = os.environ.get("KIDDOS_EXFAT_RESIZE") or shutil.which("exfat-resize")
                if not resizer:
                    raise FileNotFoundError("Install exfat-resize 2.1.2 and set KIDDOS_EXFAT_RESIZE or PATH")
                subprocess.run([resizer, str(games_file)], check=True, capture_output=True,
                               text=True, timeout=600)
            games_check = audit_games(games_file, manifest["runtime_inventory"])
            if games_check["volume_bytes"] != p3_sectors * SECTOR:
                raise ValueError("GAMES filesystem did not grow to exactly fill the final partition")
            games_offset = P3_START * SECTOR
            games_written = 0
            games_ranges = []
            source_fd = os.open(games_file, os.O_RDONLY)
            try:
                for extent_start, extent_end in data_extents(source_fd, games_file.stat().st_size):
                    offset = extent_start
                    while offset < extent_end:
                        block = os.pread(source_fd, min(CHUNK, extent_end - offset), offset)
                        if not block:
                            raise ValueError("Resized GAMES filesystem ended early")
                        if any(block):
                            write_all(fd, block, games_offset + offset)
                            games_written += len(block)
                            games_ranges.append((offset, len(block)))
                        offset += len(block)
            finally:
                os.close(source_fd)
            os.fsync(fd)
            write_all(fd, final_mbr, 0)
            os.fsync(fd)

            mbr_readback = os.pread(fd, SECTOR, 0)
            if mbr_readback != final_mbr:
                raise ValueError("Final partition table did not verify")
            verify_games_path = scratch.path / "games-readback.exfat"
            extract_ranges(fd, games_offset, p3_sectors * SECTOR, verify_games_path, games_ranges)
            games_readback = audit_games(verify_games_path, manifest["runtime_inventory"], run_fsck=False)
            if games_readback["volume_bytes"] != p3_sectors * SECTOR:
                raise ValueError("Read-back GAMES filesystem size differs from its final partition")
            mtools_config = scratch.path / "mtools.conf"
            mtools_config.write_text(
                f'mtools_skip_check=1\ndrive a: file="{device}" offset={P1_START * SECTOR}\n',
                encoding="utf-8")
            if hash_fat_file(device, "KERNEL", mtools_config) != manifest["validation"]["compact_os"]["kernel_sha256"]:
                raise ValueError("Installed stock KERNEL checksum mismatch")
            if hash_fat_file(device, "SYSTEM", mtools_config) != manifest["validation"]["compact_os"]["system_sha256"]:
                raise ValueError("Installed SYSTEM checksum mismatch")
            ptable = subprocess.check_output(["sfdisk", "--json", str(device)], text=True)
            parsed = json.loads(ptable)["partitiontable"]["partitions"]
            actual = [(entry.get("start"), entry.get("size"),
                       str(entry.get("type", "")).lower().removeprefix("0x"),
                       bool(entry.get("bootable"))) for entry in parsed]
            expected = [(P1_START, P1_SIZE, "c", True),
                        (P2_START, P2_SIZE, "83", False),
                        (P3_START, p3_sectors, "7", False)]
            if actual != expected:
                raise ValueError("Final partition table geometry did not verify")
            summary.update({"status": "verified", "compact_os_nonzero_write_bytes": core_written,
                            "games_nonzero_write_bytes": games_written,
                            "total_nonzero_write_bytes": core_written + games_written,
                            "runtime_files": games_readback["files"],
                            "runtime_directories": games_readback["directories"],
                            "filesystem_check": "clean"})
            os.close(fd)
            fd = None
            if not virtual:
                subprocess.run(["udisksctl", "power-off", "--block-device", str(device)],
                               check=True, capture_output=True, text=True, timeout=45)
            scratch.succeed()
            print(json.dumps(summary, indent=2))
            return summary
        except BaseException as error:
            (scratch.path / "provision.log").write_text(
                f"target={identity}\ncapacity_bytes={size}\nerror={type(error).__name__}: {error}\n",
                encoding="utf-8")
            scratch.fail(error)
            raise
    finally:
        if fd is not None:
            os.close(fd)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--artifacts", type=Path, required=True)
    parser.add_argument("--target", type=Path)
    parser.add_argument("--virtual", action="store_true", help="limit target to an explicitly marked test file")
    parser.add_argument("--create-virtual-bytes", type=int, help="create a sparse file under build/compact-test")
    parser.add_argument("--confirmation", help="exact identity phrase required for an applied write")
    parser.add_argument("--apply", action="store_true", help="write after identity and confirmation checks")
    args = parser.parse_args()
    if args.create_virtual_bytes is not None:
        if args.target is None:
            parser.error("--create-virtual-bytes requires --target")
        create_virtual_disk(args.target, args.create_virtual_bytes)
        return 0
    if args.target is None:
        parser.error("--target is required")
    provision(args.target, args.artifacts, virtual=args.virtual,
              confirmation=args.confirmation, apply=args.apply)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
