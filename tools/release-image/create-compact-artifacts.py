#!/usr/bin/env python3
"""Build compact host-provisioning components from the accepted factory image."""

from __future__ import annotations

import argparse
import gzip
from hashlib import sha256
import importlib.util
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

from artifact_policy import BuildScratch, memory_snapshot, preflight

ROOT = Path(__file__).resolve().parents[2]
SECTOR = 512
P1_START = 32_768
P1_SECTORS = 4_194_304
P2_START = 4_227_072
P2_SECTORS = 2_064_385
P3_START = 6_324_224
P3_SECTORS = 9_199_616
P1_UUID = "1212-3801"
P2_UUID = "66a1cba6-bd6c-4d85-8545-c508246ae2ee"
P3_GUID = "2d5d765b-f0b0-4b5d-8e49-2dd77c6d5e5f"
DISK_ID = "0xc2d0771b"
FACTORY_SOURCE_COMMIT = "168510d8f1cafb6377516e14bebba615afbc6a8a"
SOURCE_IMAGE_SHA256 = "e3268af46e859a65a13ab2ff5ee9c4f80be15aeca7a365ce6bf2866ef3ccaa36"
KERNEL_SHA256 = "3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be"
SYSTEM_SHA256 = "07373a841c47ab87a3ccab021d810cf2411a789d2fa2c78974b45aa770e89516"
GAMES_SHA256 = "0acbbb7a93ec56d9528448bb2184e1a47e597d129b333a76d4c0e132b7e27fcb"
CHUNK = 1024 * 1024
MIN_MEMORY = 1024**3
RUNTIME_DIRS = {
    ".kiddos", ".kiddos-ui-assets", "gamedata", "gamedata/retroarch",
    "gb", "gbc", "gba", "arcade", "snes", "genesis", "megadrive",
    "nes", "ngp", "ngpc", "movies", "music", "tvshows",
}

AUDIT_SPEC = importlib.util.spec_from_file_location(
    "kiddos_exfat_audit", Path(__file__).with_name("exfat-audit.py")
)
assert AUDIT_SPEC and AUDIT_SPEC.loader
AUDIT_MODULE = importlib.util.module_from_spec(AUDIT_SPEC)
AUDIT_SPEC.loader.exec_module(AUDIT_MODULE)


def digest(path: Path) -> str:
    value = sha256()
    with Path(path).open("rb", buffering=0) as stream:
        while block := stream.read(4 * CHUNK):
            value.update(block)
    return value.hexdigest()


def digest_range(path: Path, offset: int, length: int) -> str:
    value = sha256()
    with Path(path).open("rb", buffering=0) as stream:
        stream.seek(offset)
        remaining = length
        while remaining:
            block = stream.read(min(4 * CHUNK, remaining))
            if not block:
                raise ValueError("Accepted image ended during partition verification")
            value.update(block)
            remaining -= len(block)
    return value.hexdigest()


def read_manifest(path: Path) -> dict[str, str]:
    result = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        key, separator, value = line.partition("=")
        if separator:
            result[key] = value
    return result


def validate_source(image: Path, manifest_path: Path) -> dict[str, str]:
    manifest = read_manifest(manifest_path)
    expected = {
        "image_sha256": SOURCE_IMAGE_SHA256,
        "kernel_sha256": KERNEL_SHA256,
        "system_squashfs_sha256": SYSTEM_SHA256,
        "games_partition_sha256": GAMES_SHA256,
        "commit": FACTORY_SOURCE_COMMIT,
    }
    for key, value in expected.items():
        if manifest.get(key) != value:
            raise ValueError(f"Accepted source manifest has unexpected {key}")
    if manifest.get("image_variant") != "release":
        raise ValueError("Source image manifest is not a release build")
    if manifest.get("personal_media_or_network_credentials") != "included:false":
        raise ValueError("Source release manifest does not certify a content-free, credential-free image")
    if image.stat().st_size != 7_948_206_080:
        raise ValueError("Accepted source image has an unexpected size")
    actual = digest(image)
    if actual != SOURCE_IMAGE_SHA256:
        raise ValueError(f"Accepted source image SHA-256 mismatch: {actual}")
    return manifest


def validate_mbr(image: Path):
    with image.open("rb") as stream:
        sector = stream.read(SECTOR)
    if len(sector) != SECTOR or sector[510:512] != b"\x55\xaa":
        raise ValueError("Accepted image does not contain a valid MBR")
    disk_id = f"0x{struct.unpack_from('<I', sector, 440)[0]:08x}"
    if disk_id != DISK_ID:
        raise ValueError(f"Unexpected MBR disk identifier: {disk_id}")
    expected = ((P1_START, P1_SECTORS, 0x0C, True),
                (P2_START, P2_SECTORS, 0x83, False),
                (P3_START, P3_SECTORS, 0x07, False))
    entries = []
    for index in range(4):
        offset = 446 + index * 16
        record = sector[offset:offset + 16]
        entries.append((struct.unpack_from("<I", record, 8)[0],
                        struct.unpack_from("<I", record, 12)[0], record[4],
                        record[0] == 0x80))
    if tuple(entries[:3]) != expected or entries[3][1] != 0:
        raise ValueError(f"Accepted image MBR geometry differs from the baseline: {entries[:3]}")
    return sector


def sparse_copy(source: Path, source_offset: int, length: int, target: Path,
                *, remove_p3_entry=False) -> dict:
    zero = bytes(CHUNK)
    raw_hash = sha256()
    written = 0
    done = 0
    with source.open("rb", buffering=0) as src, target.open("xb", buffering=0) as dst:
        dst.truncate(length)
        src.seek(source_offset)
        while done < length:
            block = src.read(min(CHUNK, length - done))
            if not block:
                raise ValueError("Unexpected end of accepted image")
            if remove_p3_entry and done == 0:
                mutable = bytearray(block)
                mutable[446 + 2 * 16:446 + 3 * 16] = bytes(16)
                block = bytes(mutable)
            raw_hash.update(block)
            if block != zero[:len(block)]:
                dst.write(block)
                written += len(block)
            else:
                dst.seek(len(block), os.SEEK_CUR)
            done += len(block)
        dst.flush()
        dst.truncate(length)
        os.fsync(dst.fileno())
    return {"bytes": length, "sha256": raw_hash.hexdigest(),
            "nonzero_chunk_write_bytes": written}


def deterministic_gzip(source: Path, target: Path) -> dict:
    with source.open("rb", buffering=0) as raw, target.open("xb", buffering=0) as output:
        with gzip.GzipFile(filename="", fileobj=output, mode="wb", compresslevel=1, mtime=0) as compressed:
            while block := raw.read(4 * CHUNK):
                compressed.write(block)
        output.flush()
        os.fsync(output.fileno())
    return {"bytes": source.stat().st_size, "sha256": digest(source),
            "compressed_bytes": target.stat().st_size, "compressed_sha256": digest(target)}


def hash_fat_file(image: Path, relative: str, mtools_config: Path, scratch_path: Path) -> str:
    environment = dict(os.environ, MTOOLSRC=str(mtools_config))
    process = subprocess.Popen(
        ["mcopy", f"a:{relative}", "-"], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        env=environment,
    )
    assert process.stdout
    result = sha256()
    while block := process.stdout.read(4 * CHUNK):
        result.update(block)
    error = process.stderr.read() if process.stderr else b""
    status = process.wait()
    if status:
        raise ValueError(f"mcopy could not read {relative}: {error.decode(errors='replace')[-500:]}")
    return result.hexdigest()


def verify_os_core(core: Path, source: Path, source_manifest: dict,
                   scratch_path: Path) -> dict:
    table = json.loads(subprocess.check_output(["sfdisk", "--json", str(core)], text=True))["partitiontable"]
    if (table.get("label"), table.get("id", "").lower(), table.get("sectorsize")) != (
            "dos", DISK_ID, SECTOR):
        raise ValueError("Compact OS component changed the MBR format or disk identifier")
    parts = table.get("partitions", [])
    expected = [(P1_START, P1_SECTORS, "c"), (P2_START, P2_SECTORS, "83")]
    actual = [(part.get("start"), part.get("size"), part.get("type", "").lower().removeprefix("0x"))
              for part in parts]
    if actual != expected:
        raise ValueError(f"Compact OS component has unexpected partition entries: {actual}")
    original_boot = validate_mbr(source)
    with core.open("rb") as stream:
        core_boot = stream.read(SECTOR)
    expected_boot = bytearray(original_boot)
    expected_boot[446 + 2 * 16:446 + 3 * 16] = bytes(16)
    if core_boot != bytes(expected_boot):
        raise ValueError("Compact OS component changed bytes outside the omitted GAMES MBR entry")
    source_storage = digest_range(source, P2_START * SECTOR, P2_SECTORS * SECTOR)
    if source_storage != source_manifest.get("storage_partition_sha256"):
        raise ValueError("STORAGE partition bytes differ from the accepted manifest")
    config = scratch_path / "mtools.conf"
    config.write_text(f'mtools_skip_check=1\ndrive a: file="{core}" offset={P1_START * SECTOR}\n',
                      encoding="utf-8")
    if hash_fat_file(core, "KERNEL", config, scratch_path) != KERNEL_SHA256:
        raise ValueError("Compact OS component does not contain the byte-identical stock KERNEL")
    if hash_fat_file(core, "SYSTEM", config, scratch_path) != SYSTEM_SHA256:
        raise ValueError("Compact OS component does not contain the accepted SYSTEM artifact")
    return {"disk_identifier": DISK_ID, "partition_count": 2,
            "storage_sha256": source_storage, "kernel_sha256": KERNEL_SHA256,
            "system_sha256": SYSTEM_SHA256}


def verify_games(games: Path, runtime_inventory: Path) -> dict:
    result = subprocess.run(["fsck.exfat", "-n", str(games)], check=True,
                            capture_output=True, text=True)
    audit = AUDIT_MODULE.ExfatAudit(games)
    try:
        inventory = audit.audit(runtime_inventory)
    finally:
        audit.close()
    if (inventory["label"], inventory["volume_guid"]) != ("GAMES", P3_GUID):
        raise ValueError("Compact GAMES component changed the accepted label or GUID")
    dirs = set(inventory["directories"])
    if not RUNTIME_DIRS.issubset(dirs):
        raise ValueError(f"Mandatory runtime directories missing: {sorted(RUNTIME_DIRS - dirs)}")
    return {"label": inventory["label"], "volume_guid": inventory["volume_guid"],
            "files": len(inventory["files"]), "directories": len(inventory["directories"]),
            "filesystem_check": "clean"}


def build(source: Path, release_manifest: Path, runtime_inventory: Path,
          output: Path):
    output = output.resolve()
    if not output.is_relative_to(ROOT / "build") or output.is_relative_to(ROOT / "build/factory-release"):
        raise ValueError("Compact outputs must be placed under build/ outside protected factory-release paths")
    if output.exists():
        raise FileExistsError(f"Refusing to replace an existing artifact directory: {output}")
    preflight(ROOT, 18 * 1024**3)
    memory_before = memory_snapshot()
    scratch = BuildScratch("compact-artifacts", reserve_bytes=18 * 1024**3)
    log = []
    try:
        source = source.resolve(strict=True)
        release_data = validate_source(source, release_manifest)
        original_mbr = validate_mbr(source)
        if memory_snapshot().get("available_bytes") is not None and \
                memory_snapshot()["available_bytes"] < MIN_MEMORY:
            raise OSError("Build stopped because less than 1 GiB of RAM is available")
        core_length = P3_START * SECTOR
        games_offset = P3_START * SECTOR
        games_length = P3_SECTORS * SECTOR
        core_raw = scratch.path / "compact-os.img"
        games_raw = scratch.path / "games-template.exfat"
        core_result = sparse_copy(source, 0, core_length, core_raw, remove_p3_entry=True)
        log.append(f"compact-os raw created: {core_result}")
        games_result = sparse_copy(source, games_offset, games_length, games_raw)
        log.append(f"games-template raw created: {games_result}")
        if games_result["sha256"] != GAMES_SHA256:
            raise ValueError("Extracted GAMES component checksum differs from the accepted image")
        os_validation = verify_os_core(core_raw, source, release_data, scratch.path)
        games_validation = verify_games(games_raw, runtime_inventory)
        runtime_data = json.loads(Path(runtime_inventory).read_text(encoding="utf-8"))
        builder_commit = subprocess.check_output(
            ["git", "-C", ROOT, "rev-parse", "HEAD"], text=True
        ).strip()
        log.append(f"compact OS checks passed: {os_validation}")
        log.append(f"GAMES checks passed: {games_validation}")

        stage = scratch.path / "release"
        stage.mkdir()
        core_zip = stage / "compact-os.img.gz"
        games_zip = stage / "games-template.exfat.gz"
        core_artifact = deterministic_gzip(core_raw, core_zip)
        games_artifact = deterministic_gzip(games_raw, games_zip)
        log.append(f"compressed components created: core={core_artifact}, games={games_artifact}")
        if memory_snapshot().get("available_bytes") is not None and \
                memory_snapshot()["available_bytes"] < MIN_MEMORY:
            raise OSError("Build stopped because memory fell below the 1 GiB reserve")

        report = {
            "format": "KIDDOS_COMPACT_FACTORY_V1",
            "status": "host-virtual-validation-candidate; physical-acceptance-pending",
            "source_commit": release_data["commit"],
            "source_image_sha256": SOURCE_IMAGE_SHA256,
            "builder_commit": builder_commit,
            "builder_script_sha256": digest(Path(__file__).resolve()),
            "provisioner_script_sha256": digest(Path(__file__).resolve().with_name("provision-compact.py")),
            "components": {"compact_os": core_artifact, "games_template": games_artifact},
            "geometry": {
                "sector_bytes": SECTOR, "mbr_disk_identifier": DISK_ID,
                "p1_start": P1_START, "p1_sectors": P1_SECTORS, "p1_uuid": P1_UUID,
                "p2_start": P2_START, "p2_sectors": P2_SECTORS, "p2_uuid": P2_UUID,
                "p3_start": P3_START, "p3_template_sectors": P3_SECTORS,
                "p3_label": "GAMES", "p3_volume_guid": P3_GUID,
            },
            "host_write_estimate": {
                "compact_os_nonzero_chunk_bytes": core_result["nonzero_chunk_write_bytes"],
                "games_template_nonzero_chunk_bytes": games_result["nonzero_chunk_write_bytes"],
                "base_total_bytes": core_result["nonzero_chunk_write_bytes"] +
                                    games_result["nonzero_chunk_write_bytes"],
                "note": "Additional exFAT growth metadata writes vary by target capacity; the 64 GB virtual run measured the upper test case.",
            },
            "validation": {"compact_os": os_validation, "games_template": games_validation},
            "resources": {"before": memory_before, "after": memory_snapshot()},
            "source_manifest_sha256": digest(release_manifest),
            "runtime_inventory": runtime_data,
        }
        manifest_out = stage / "manifest.json"
        manifest_out.write_text(json.dumps(report, sort_keys=True, indent=2) + "\n", encoding="utf-8")
        sums_out = stage / "SHA256SUMS"
        sums_out.write_text("".join(f"{digest(path)}  {path.name}\n" for path in
                                   (core_zip, games_zip, manifest_out)), encoding="ascii")
        (stage / "build.log").write_text("\n".join(log) + "\n", encoding="utf-8")
        output.parent.mkdir(parents=True, exist_ok=True)
        output.parent.stat()
        stage.rename(output)
        scratch.succeed()
        print(json.dumps(report, sort_keys=True, indent=2))
        return report
    except BaseException as error:
        (scratch.path / "build.log").write_text(
            "\n".join(log + [f"FAILED: {type(error).__name__}: {error}"]) + "\n",
            encoding="utf-8",
        )
        failed_path = scratch.fail(error)
        print(f"Build failed; retained scratch and logs at {failed_path}", file=sys.stderr)
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-image", type=Path, required=True)
    parser.add_argument("--release-manifest", type=Path, required=True)
    parser.add_argument("--runtime-inventory", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    build(args.source_image, args.release_manifest, args.runtime_inventory, args.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
