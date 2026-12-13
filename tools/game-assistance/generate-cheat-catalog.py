#!/usr/bin/env python3
"""Build the pinned, exact-ROM KiddOS Game Assistance catalog."""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from urllib.parse import quote


UPSTREAM = "libretro/libretro-database"
UPSTREAM_COMMIT = "349eee8f742f3990570f210b2f15da7614acab88"
FORMAT = "KIDDOS_GAME_ASSISTANCE_CATALOG_V1"

# These entries mirror GamePlatform.hpp's canonical platform IDs and installed
# core mappings. Arcade is intentionally omitted: FBNeo's .cht records use a
# different native schema and archive/set matching has not been verified.
PLATFORMS = (
    {
        "id": "gb", "dat": "Nintendo - Game Boy.dat",
        "cht": "Nintendo - Game Boy", "extensions": {".gb"},
        "core_file": "gambatte_libretro.so", "core_library": "Gambatte",
        "code_suffixes": {"game genie", "gameshark"},
    },
    {
        "id": "gbc", "dat": "Nintendo - Game Boy Color.dat",
        "cht": "Nintendo - Game Boy Color", "extensions": {".gbc"},
        "core_file": "gambatte_libretro.so", "core_library": "Gambatte",
        "code_suffixes": {"game genie", "gameshark"},
    },
    {
        "id": "gba", "dat": "Nintendo - Game Boy Advance.dat",
        "cht": "Nintendo - Game Boy Advance", "extensions": {".gba"},
        "core_file": "mgba_libretro.so", "core_library": "mGBA",
        "code_suffixes": {
            "code breaker", "codebreaker", "gameshark", "action replay",
        },
    },
    {
        "id": "nes", "dat": "Nintendo - Nintendo Entertainment System.dat",
        "cht": "Nintendo - Nintendo Entertainment System",
        "extensions": {".nes"}, "core_file": "fceumm_libretro.so",
        "core_library": "FCEUmm",
        "code_suffixes": {"game genie", "action replay"},
    },
    {
        "id": "snes", "dat": "Nintendo - Super Nintendo Entertainment System.dat",
        "cht": "Nintendo - Super Nintendo Entertainment System",
        "extensions": {".sfc", ".smc"}, "core_file": "snes9x_libretro.so",
        "core_library": "Snes9x",
        "code_suffixes": {"game genie", "action replay"},
    },
    {
        "id": "genesis", "dat": "Sega - Mega Drive - Genesis.dat",
        "cht": "Sega - Mega Drive - Genesis",
        "extensions": {".gen", ".md", ".bin", ".smd"},
        "core_file": "genesis_plus_gx_libretro.so",
        "core_library": "Genesis Plus GX",
        "code_suffixes": {"game genie", "action replay"},
    },
    {
        "id": "ngp", "dat": "SNK - Neo Geo Pocket.dat",
        "cht": "SNK - Neo Geo Pocket", "extensions": {".ngp"},
        "core_file": "beetle_ngp_libretro.so", "core_library": "Beetle NeoPop",
        "code_suffixes": set(),
    },
    {
        "id": "ngpc", "dat": "SNK - Neo Geo Pocket Color.dat",
        "cht": "SNK - Neo Geo Pocket Color", "extensions": {".ngc"},
        "core_file": "beetle_ngp_libretro.so", "core_library": "Beetle NeoPop",
        "code_suffixes": set(),
    },
)

ALL_CODE_SUFFIXES = sorted(
    {suffix for platform in PLATFORMS for suffix in platform["code_suffixes"]},
    key=len, reverse=True,
)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def normalize_database_filename_title(title: str) -> str:
    """Reverse the upstream CHT filename convention for ampersands only."""
    return title.replace("&", "_")


def split_cheat_system_suffix(stem: str, allowed: set[str]) -> tuple[str, str] | None:
    """Strip only an explicitly core-compatible upstream code-type suffix."""
    for suffix in ALL_CODE_SUFFIXES:
        ending = f" ({suffix})"
        if stem.casefold().endswith(ending.casefold()):
            if suffix.casefold() not in {item.casefold() for item in allowed}:
                return None
            return stem[:-len(ending)], suffix
    return stem, ""


def _unquote(value: str) -> str:
    # DAT title strings use backslash quoting. No other interpretation or
    # title similarity rule is permitted by the catalog join.
    result: list[str] = []
    escaped = False
    for char in value:
        if escaped:
            result.append(char)
            escaped = False
        elif char == "\\":
            escaped = True
        else:
            result.append(char)
    if escaped:
        result.append("\\")
    return "".join(result)


def parse_no_intro_dat(text: str, extensions: set[str]) -> dict[str, set[tuple[str, int, str, str]]]:
    """Return title -> exact (MD5, size, SHA1, title) records."""
    entries: dict[str, set[tuple[str, int, str, str]]] = {}
    blocks = re.split(r"\bgame\s*\(", text)[1:]
    for block in blocks:
        block = block.split("\n)", 1)[0]
        title_match = re.search(r'^\s*name\s+"(.*)"\s*$', block, re.M)
        if not title_match:
            continue
        title = _unquote(title_match.group(1))
        key = normalize_database_filename_title(title)
        for line in block.splitlines():
            if not re.match(r"^\s*rom\s*\(", line):
                continue
            name_match = re.search(r'\bname\s+"([^"]+)"', line)
            md5_match = re.search(r"\bmd5\s+([0-9A-Fa-f]{32})", line)
            size_match = re.search(r"\bsize\s+(\d+)", line)
            sha1_match = re.search(r"\bsha1\s+([0-9A-Fa-f]{40})", line)
            if not (name_match and md5_match and size_match and sha1_match):
                continue
            if Path(name_match.group(1)).suffix.lower() not in extensions:
                continue
            record = (
                md5_match.group(1).lower(), int(size_match.group(1)),
                sha1_match.group(1).lower(), title,
            )
            entries.setdefault(key, set()).add(record)
    return entries


def parse_cht_has_usable_record(text: str) -> bool:
    count_match = re.search(r"^\s*cheats\s*=\s*(\d+)\s*$", text, re.M)
    if not count_match:
        return False
    count = int(count_match.group(1))
    if count <= 0 or count > 10000:
        return False
    fields: dict[int, dict[str, str]] = {}
    for line in text.splitlines():
        key, sep, value = line.partition("=")
        if not sep:
            continue
        match = re.fullmatch(r"\s*cheat(\d+)_(desc|code)\s*", key)
        if not match:
            continue
        quoted = re.fullmatch(r'\s*"(.*)"\s*', value)
        if not quoted:
            continue
        index = int(match.group(1))
        if index >= count:
            continue
        fields.setdefault(index, {})[match.group(2)] = quoted.group(1)
    # Some upstream systems contain address templates with unknown values
    # (for example ``0D81:??``). They are source records, not activatable
    # cheats, and must not become choices in Parent Center.
    return any(record.get("desc") and record.get("code") and
               "?" not in record["code"]
               for record in fields.values())


def exact_metadata_for_cht(
    stem: str,
    platform: dict[str, object],
    dat_entries: dict[str, set[tuple[str, int, str, str]]],
) -> tuple[set[tuple[str, int, str, str]], str] | None:
    split = split_cheat_system_suffix(stem, platform["code_suffixes"])
    if split is None:
        return None
    base_title, code_system = split
    key = normalize_database_filename_title(base_title)
    records = dat_entries.get(key)
    if not records:
        return None
    # A filename transform collision, repeated title with different ROM
    # revisions, or multiple same-platform dump records is not guessed.
    exact_titles = {record[3] for record in records}
    if len(exact_titles) != 1 or len(records) != 1:
        return None
    return records, code_system


def _encode_field(value: str) -> str:
    return quote(value, safe="-_.() /&'!+,:;[]")


def _git_output(source: Path, *args: str) -> str:
    return subprocess.check_output(
        ["git", "-C", str(source), *args], text=True, stderr=subprocess.PIPE
    ).strip()


def verify_upstream_checkout(source: Path) -> None:
    actual = _git_output(source, "rev-parse", "HEAD")
    if actual != UPSTREAM_COMMIT:
        raise ValueError(f"upstream revision mismatch: expected {UPSTREAM_COMMIT}, got {actual}")
    staged = subprocess.run(
        ["git", "-C", str(source), "diff", "--cached", "--quiet"],
        check=False,
    ).returncode
    if staged != 0:
        raise ValueError("pinned upstream checkout has staged changes")
    changed = subprocess.check_output(
        ["git", "-C", str(source), "diff", "--name-only", "-z"],
    ).decode("utf-8", errors="surrogateescape").split("\0")
    changed = [item for item in changed if item]
    untracked = subprocess.check_output(
        ["git", "-C", str(source), "ls-files", "--others", "--exclude-standard", "-z"],
    ).decode("utf-8", errors="surrogateescape").split("\0")
    if any(item for item in untracked):
        raise ValueError("pinned upstream checkout contains untracked files")
    # Some upstream .cht blobs are committed with CRLF despite the repository's
    # eol=lf rule. Permit only this exact worktree normalization difference.
    for relative in changed:
        tracked = subprocess.check_output(
            ["git", "-C", str(source), "show", f"HEAD:{relative}"]
        )
        current = (source / relative).read_bytes()
        normalize = lambda data: data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
        if normalize(tracked) != normalize(current):
            raise ValueError(f"pinned upstream checkout has local content changes: {relative}")


def _normalized_source_bytes(path: Path) -> bytes:
    raw = path.read_bytes()
    raw = raw.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    try:
        text = raw.decode("utf-8", errors="strict")
    except UnicodeDecodeError:
        # Several upstream legacy cheat descriptions use Windows-1252. CHT
        # syntax and cheat code values are ASCII; transcode descriptions so
        # the KiddOS UTF-8 renderer can display them without changing codes.
        text = raw.decode("cp1252", errors="strict")
    return text.encode("utf-8")


def build_records(source: Path) -> tuple[list[dict[str, object]], dict[str, bytes], dict[str, int]]:
    rows: list[dict[str, object]] = []
    blocks: dict[str, bytes] = {}
    report: dict[str, int] = {}

    for platform in PLATFORMS:
        dat_path = source / "metadat" / "no-intro" / str(platform["dat"])
        cht_dir = source / "cht" / str(platform["cht"])
        if not dat_path.is_file() or not cht_dir.is_dir():
            raise ValueError(f"pinned upstream input missing for {platform['id']}")
        dat_entries = parse_no_intro_dat(
            dat_path.read_text(encoding="utf-8"), platform["extensions"]
        )
        counts = {"dat_hashes": len({row[0] for values in dat_entries.values() for row in values}),
                  "unmatched": 0, "ambiguous": 0, "invalid": 0,
                  "unsupported_suffix": 0, "files": 0, "rom_hashes": 0,
                  "bytes": 0}
        candidates: list[dict[str, object]] = []

        for path in sorted(cht_dir.glob("*.cht"), key=lambda item: item.name.casefold()):
            split = split_cheat_system_suffix(path.stem, platform["code_suffixes"])
            if split is None:
                if any(path.stem.endswith(f" ({suffix})") for suffix in ALL_CODE_SUFFIXES):
                    counts["unsupported_suffix"] += 1
                continue
            base_title, code_system = split
            records = dat_entries.get(normalize_database_filename_title(base_title))
            if not records:
                counts["unmatched"] += 1
                continue
            titles = {record[3] for record in records}
            if len(titles) != 1 or len(records) != 1:
                counts["ambiguous"] += 1
                continue
            raw = _normalized_source_bytes(path)
            text = raw.decode("utf-8", errors="strict")
            if not parse_cht_has_usable_record(text):
                counts["invalid"] += 1
                continue
            md5, size, sha1, title = next(iter(records))
            block_hash = sha256(raw)
            blocks.setdefault(block_hash, raw)
            candidates.append({
                "platform": str(platform["id"]),
                "md5": md5,
                "rom_size": size,
                "rom_sha1": sha1,
                "core_file": str(platform["core_file"]),
                "core_library": str(platform["core_library"]),
                "title": title,
                "block_sha256": block_hash,
                "block": raw,
                "source": path.relative_to(source).as_posix(),
                "code_system": code_system,
            })

        candidates.sort(key=lambda row: (
            str(row["md5"]), str(row["title"]).casefold(),
            str(row["source"]).casefold(), str(row["block_sha256"]),
        ))
        rows.extend(candidates)
        counts["files"] = len(candidates)
        counts["rom_hashes"] = len({str(row["md5"]) for row in candidates})
        counts["bytes"] = sum(len(row["block"]) for row in candidates)
        report[str(platform["id"])] = counts

    return rows, blocks, report


def render_catalog(rows: list[dict[str, object]], blocks: dict[str, bytes]) -> tuple[bytes, bytes]:
    blob = bytearray()
    offsets: dict[str, tuple[int, int]] = {}
    for block_hash in sorted(blocks):
        block = blocks[block_hash]
        offsets[block_hash] = (len(blob), len(block))
        blob.extend(block)
    blob_bytes = bytes(blob)
    header = [
        FORMAT,
        f"upstream={UPSTREAM}",
        f"upstream_commit={UPSTREAM_COMMIT}",
        f"blob_bytes={len(blob_bytes)}",
        f"blob_sha256={sha256(blob_bytes)}",
        f"entry_count={len(rows)}",
        "# columns: platform,md5,rom_size,rom_sha1,core_file,core_library,title,offset,length,cht_sha256,source_cht",
    ]
    for row in rows:
        offset, length = offsets[str(row["block_sha256"])]
        fields = (
            row["platform"], row["md5"], row["rom_size"], row["rom_sha1"],
            row["core_file"], row["core_library"], row["title"], offset,
            length, row["block_sha256"], row["source"],
        )
        header.append("\t".join(_encode_field(str(field)) for field in fields))
    return ("\n".join(header) + "\n").encode("utf-8"), blob_bytes


def render_trust_header(catalog_bytes: bytes, blob_bytes: bytes, entry_count: int) -> bytes:
    catalog_hash = sha256(catalog_bytes)
    bundle_directory = f"catalogs/{catalog_hash}"
    contents = f'''// Generated by tools/game-assistance/generate-cheat-catalog.py.
// Do not edit by hand; this digest anchors the offline data package.
#pragma once

#include <cstddef>

namespace KiddosGames {{
namespace GameAssistanceCatalogTrust {{
inline constexpr char kCatalogDirectory[] = "{bundle_directory}";
inline constexpr char kCatalogSha256[] = "{catalog_hash}";
inline constexpr char kBlobSha256[] = "{sha256(blob_bytes)}";
inline constexpr std::size_t kBlobBytes = {len(blob_bytes)};
inline constexpr std::size_t kEntryCount = {entry_count};
inline constexpr char kUpstreamCommit[] = "{UPSTREAM_COMMIT}";
}} // namespace GameAssistanceCatalogTrust
}} // namespace KiddosGames
'''
    return contents.encode("utf-8")


def write_package(
    source: Path,
    output_root: Path,
    trust_header: Path,
    catalog_bytes: bytes,
    blob_bytes: bytes,
    entry_count: int,
) -> Path:
    catalog_hash = sha256(catalog_bytes)
    relative_directory = Path("catalogs") / catalog_hash
    final_directory = output_root / relative_directory
    output_root.mkdir(parents=True, exist_ok=True)
    notice = (
        "KiddOS Game Assistance catalog\n\n"
        f"The cheat records are selected from {UPSTREAM}, revision "
        f"{UPSTREAM_COMMIT}. The upstream repository describes its .cht "
        "records as plain-text RetroArch cheat data; the repository's "
        "CC BY-SA 4.0 license is included as LICENSE.\n\n"
        "ROM identity metadata is selected from the No-Intro DAT files "
        "within that same pinned revision. Each catalog row binds one "
        "supported raw-ROM extension, exact platform, exact MD5, byte "
        "size, SHA-1 metadata, and installed Libretro core to a specific "
        "upstream .cht file. Catalog generation rejects title-only joins, "
        "ambiguous revisions, unsupported code-system suffixes and "
        "unparseable cheat records. Entries whose only values are upstream "
        "unknown-code placeholders (such as ``??``) are not catalogued as "
        "usable assistance. Line endings are normalized and legacy "
        "Windows-1252 text is transcoded to UTF-8 where required; cheat code "
        "values are retained from upstream. No ROM "
        "data is included.\n\n"
        "The package uses the upstream content under CC BY-SA 4.0; any "
        "redistribution of modified or combined source data must retain "
        "attribution and the same license.\n"
    )
    expected = {
        "catalog.tsv": catalog_bytes,
        "cheats.bin": blob_bytes,
        "LICENSE": (source / "LICENSE").read_bytes(),
        "NOTICE.md": notice.encode("utf-8"),
        "catalog.sha256": (catalog_hash + "\n").encode("ascii"),
        "cheats.sha256": (sha256(blob_bytes) + "\n").encode("ascii"),
    }
    if final_directory.exists():
        if not all((final_directory / name).is_file() and
                   (final_directory / name).read_bytes() == data
                   for name, data in expected.items()):
            raise ValueError(f"existing bundle directory conflicts with generated data: {final_directory}")
    else:
        final_directory.parent.mkdir(parents=True, exist_ok=True)
        stage = Path(tempfile.mkdtemp(prefix=".catalog-stage-", dir=final_directory.parent))
        try:
            for name, data in expected.items():
                (stage / name).write_bytes(data)
            (stage / "NOTICE.md").write_text(notice, encoding="utf-8")
            for path in stage.iterdir():
                path.chmod(0o644)
            os.replace(stage, final_directory)
        finally:
            if stage.exists():
                shutil.rmtree(stage)

    header_bytes = render_trust_header(catalog_bytes, blob_bytes, entry_count)
    trust_header.parent.mkdir(parents=True, exist_ok=True)
    temporary_header = trust_header.with_name(trust_header.name + ".tmp")
    temporary_header.write_bytes(header_bytes)
    os.replace(temporary_header, trust_header)
    return final_directory


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, required=True,
                        help="clean checkout of pinned libretro/libretro-database")
    parser.add_argument("--output-root", type=Path, required=True,
                        help="cheat-data root that will contain catalogs/<sha256>/")
    parser.add_argument("--trust-header", type=Path, required=True,
                        help="generated C++ digest anchor included by KiddOS")
    parser.add_argument("--skip-git-check", action="store_true",
                        help="only for isolated unit tests; never use for release generation")
    args = parser.parse_args()
    source = args.source.resolve()
    if not args.skip_git_check:
        verify_upstream_checkout(source)
    rows, blocks, report = build_records(source)
    if not rows:
        raise SystemExit("No exact compatible cheat records were generated")
    catalog_bytes, blob_bytes = render_catalog(rows, blocks)
    package = write_package(source, args.output_root.resolve(),
                            args.trust_header.resolve(), catalog_bytes,
                            blob_bytes, len(rows))
    print(f"upstream={UPSTREAM}@{UPSTREAM_COMMIT}")
    for platform in PLATFORMS:
        item = report[str(platform["id"])]
        print(f"{platform['id']}: rom_hashes={item['rom_hashes']} cht_records={item['files']} bytes={item['bytes']}")
    print(f"entries={len(rows)} unique_cht_blocks={len(blocks)} blob_bytes={len(blob_bytes)}")
    print(f"catalog_bytes={len(catalog_bytes)} catalog_sha256={sha256(catalog_bytes)}")
    print(f"bundle={package}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
