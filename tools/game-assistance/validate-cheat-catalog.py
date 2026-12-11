#!/usr/bin/env python3
"""Validate a generated, app-pinned KiddOS cheat data package."""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
from pathlib import Path
import re
import sys
from urllib.parse import unquote

_GENERATOR_SPEC = importlib.util.spec_from_file_location(
    "kiddos_generate_cheat_catalog", Path(__file__).with_name("generate-cheat-catalog.py")
)
assert _GENERATOR_SPEC is not None and _GENERATOR_SPEC.loader is not None
_GENERATOR = importlib.util.module_from_spec(_GENERATOR_SPEC)
_GENERATOR_SPEC.loader.exec_module(_GENERATOR)
FORMAT = _GENERATOR.FORMAT
PLATFORMS = _GENERATOR.PLATFORMS
UPSTREAM_COMMIT = _GENERATOR.UPSTREAM_COMMIT


def parse_records(catalog: bytes) -> tuple[dict[str, str], list[list[str]]]:
    try:
        lines = catalog.decode("utf-8", errors="strict").splitlines()
    except UnicodeDecodeError as error:
        raise ValueError("catalog is not valid UTF-8") from error
    if not lines or lines[0] != FORMAT:
        raise ValueError("catalog format header mismatch")
    metadata: dict[str, str] = {}
    index = 1
    while index < len(lines) and not lines[index].startswith("#"):
        key, sep, value = lines[index].partition("=")
        if not sep or key in metadata:
            raise ValueError(f"invalid catalog metadata at line {index + 1}")
        metadata[key] = value
        index += 1
    while index < len(lines) and lines[index].startswith("#"):
        index += 1
    rows = [line.split("\t") for line in lines[index:] if line]
    if any(len(row) != 11 for row in rows):
        raise ValueError("catalog row does not have eleven fields")
    return metadata, rows


def validate_package(bundle: Path, trust_header: Path | None = None) -> dict[str, object]:
    catalog_path = bundle / "catalog.tsv"
    blob_path = bundle / "cheats.bin"
    if not all(path.is_file() for path in (catalog_path, blob_path,
                                            bundle / "LICENSE",
                                            bundle / "NOTICE.md",
                                            bundle / "catalog.sha256",
                                            bundle / "cheats.sha256")):
        raise ValueError("bundle is missing catalog, data, attribution, license, or checksum files")
    catalog = catalog_path.read_bytes()
    blob = blob_path.read_bytes()
    catalog_hash = hashlib.sha256(catalog).hexdigest()
    blob_hash = hashlib.sha256(blob).hexdigest()
    if catalog_hash != (bundle / "catalog.sha256").read_text().strip():
        raise ValueError("catalog checksum sidecar mismatch")
    if blob_hash != (bundle / "cheats.sha256").read_text().strip():
        raise ValueError("cheat blob checksum sidecar mismatch")
    if bundle.name != catalog_hash:
        raise ValueError("catalog directory name is not its catalog SHA-256")
    metadata, rows = parse_records(catalog)
    if metadata.get("upstream_commit") != UPSTREAM_COMMIT:
        raise ValueError("upstream pin mismatch")
    if metadata.get("blob_bytes") != str(len(blob)) or metadata.get("blob_sha256") != blob_hash:
        raise ValueError("catalog blob identity mismatch")
    if metadata.get("entry_count") != str(len(rows)):
        raise ValueError("catalog entry count mismatch")
    if not (bundle / "LICENSE").read_bytes():
        raise ValueError("upstream license is empty")
    notice = (bundle / "NOTICE.md").read_text(encoding="utf-8")
    if UPSTREAM_COMMIT not in notice or "CC BY-SA 4.0" not in notice:
        raise ValueError("upstream attribution or license notice is incomplete")

    systems = {str(item["id"]): item for item in PLATFORMS}
    counts: dict[str, dict[str, int]] = {}
    unique_sources: set[tuple[str, str, str]] = set()
    unique_roms: dict[str, set[str]] = {}
    for number, row in enumerate(rows, start=1):
        (platform, md5, size_text, sha1, core_file, core_library,
         title_encoded, offset_text, length_text, cht_sha, source_encoded) = row
        spec = systems.get(platform)
        if spec is None:
            raise ValueError(f"unsupported platform in row {number}: {platform}")
        if (core_file != spec["core_file"] or core_library != spec["core_library"]):
            raise ValueError(f"wrong emulator core in row {number}: {platform}")
        if (not re.fullmatch(r"[0-9a-f]{32}", md5) or
                not re.fullmatch(r"[0-9a-f]{40}", sha1) or
                not re.fullmatch(r"[0-9a-f]{64}", cht_sha)):
            raise ValueError(f"invalid exact hash metadata in row {number}")
        try:
            size, offset, length = map(int, (size_text, offset_text, length_text))
        except ValueError as error:
            raise ValueError(f"invalid numeric metadata in row {number}") from error
        if size <= 0 or offset < 0 or length <= 0 or offset + length > len(blob):
            raise ValueError(f"invalid ROM size or blob range in row {number}")
        decoded_title = unquote(title_encoded, errors="strict")
        source = unquote(source_encoded, errors="strict")
        if not decoded_title or not source.startswith("cht/") or "\x00" in source:
            raise ValueError(f"invalid source/title field in row {number}")
        parts = Path(source).parts
        if any(part in ("", ".", "..") for part in parts):
            raise ValueError(f"unsafe source path in row {number}")
        if not source.startswith(f"cht/{spec['cht']}/") or not source.endswith(".cht"):
            raise ValueError(f"source cheat is from the wrong upstream system in row {number}")
        identity = (platform, md5, source)
        if identity in unique_sources:
            raise ValueError(f"duplicate source record in row {number}")
        unique_sources.add(identity)
        block = blob[offset:offset + length]
        if hashlib.sha256(block).hexdigest() != cht_sha:
            raise ValueError(f"cheat data checksum mismatch in row {number}")
        try:
            text = block.decode("utf-8", errors="strict")
        except UnicodeDecodeError as error:
            raise ValueError(f"cheat data is not valid UTF-8 in row {number}") from error
        if not re.search(r"^\s*cheats\s*=\s*[1-9][0-9]*\s*$", text, re.M):
            raise ValueError(f"invalid Libretro cheat record in row {number}")
        if not re.search(r'^\s*cheat\d+_desc\s*=\s*".+"\s*$', text, re.M) or not re.search(
            r'^\s*cheat\d+_code\s*=\s*".+"\s*$', text, re.M
        ):
            raise ValueError(f"cheat file has no usable description/code pair in row {number}")
        if not _GENERATOR.parse_cht_has_usable_record(text):
            raise ValueError(f"cheat file contains only unusable placeholder codes in row {number}")
        counts.setdefault(platform, {"records": 0, "rom_hashes": 0})["records"] += 1
        unique_roms.setdefault(platform, set()).add(md5)

    for platform, hashes in unique_roms.items():
        counts[platform]["rom_hashes"] = len(hashes)
    if "arcade" in unique_roms:
        raise ValueError("FBNeo Arcade is deliberately outside this catalog")
    if trust_header is not None:
        header = trust_header.read_text(encoding="utf-8")
        for key, value in (
            ("kCatalogSha256", catalog_hash),
            ("kBlobSha256", blob_hash),
            ("kBlobBytes", str(len(blob))),
            ("kEntryCount", str(len(rows))),
        ):
            if not re.search(rf"\b{key}(?:\[\])?\s*=\s*(?:\"{re.escape(value)}\"|{re.escape(value)})\s*;", header):
                raise ValueError(f"compiled trust header does not pin {key}")
    return {
        "catalog_sha256": catalog_hash,
        "blob_sha256": blob_hash,
        "catalog_bytes": len(catalog),
        "blob_bytes": len(blob),
        "records": len(rows),
        "platforms": counts,
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--trust-header", type=Path)
    args = parser.parse_args()
    try:
        result = validate_package(args.bundle, args.trust_header)
    except (OSError, ValueError) as error:
        print(f"catalog validation failed: {error}", file=sys.stderr)
        return 1
    print(f"catalog_sha256={result['catalog_sha256']}")
    print(f"blob_sha256={result['blob_sha256']}")
    print(f"catalog_bytes={result['catalog_bytes']} blob_bytes={result['blob_bytes']}")
    print(f"records={result['records']}")
    for platform, counts in result["platforms"].items():
        print(f"{platform}: rom_hashes={counts['rom_hashes']} records={counts['records']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
