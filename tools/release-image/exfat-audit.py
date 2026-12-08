#!/usr/bin/env python3
"""Read-only audit of a KiddOS exFAT partition image and its runtime files."""

from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct
import uuid


class ExfatAudit:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.stream = self.path.open("rb")
        self.size = self.path.stat().st_size
        boot = self._read_at(0, 512)
        if boot[3:11] != b"EXFAT   " or boot[510:512] != b"\x55\xaa":
            raise ValueError("Input does not contain an exFAT volume boot sector at byte zero")
        self.bytes_per_sector = 1 << boot[108]
        self.sectors_per_cluster = 1 << boot[109]
        self.cluster_size = self.bytes_per_sector * self.sectors_per_cluster
        self.fat_offset = struct.unpack_from("<I", boot, 80)[0] * self.bytes_per_sector
        self.fat_length = struct.unpack_from("<I", boot, 84)[0] * self.bytes_per_sector
        self.heap_offset = struct.unpack_from("<I", boot, 88)[0] * self.bytes_per_sector
        self.cluster_count = struct.unpack_from("<I", boot, 92)[0]
        self.root_cluster = struct.unpack_from("<I", boot, 96)[0]
        self.volume_length = struct.unpack_from("<Q", boot, 72)[0] * self.bytes_per_sector
        if (self.bytes_per_sector < 512 or self.bytes_per_sector > 4096
                or self.cluster_size < self.bytes_per_sector
                or self.heap_offset >= self.volume_length
                or self.volume_length > self.size
                or self.cluster_count < 1
                or self.heap_offset + self.cluster_count * self.cluster_size > self.volume_length
                or self.fat_length < (self.cluster_count + 2) * 4
                or self.root_cluster < 2 or self.root_cluster >= self.cluster_count + 2):
            raise ValueError("Invalid or unsupported exFAT geometry")

    def close(self):
        self.stream.close()

    def _read_at(self, offset: int, length: int) -> bytes:
        if offset < 0 or length < 0 or offset + length > self.size:
            raise ValueError("exFAT read exceeds the image bounds")
        self.stream.seek(offset)
        data = self.stream.read(length)
        if len(data) != length:
            raise ValueError("Short read from exFAT image")
        return data

    def cluster_offset(self, cluster: int) -> int:
        if not 2 <= cluster < self.cluster_count + 2:
            raise ValueError(f"Invalid exFAT cluster number: {cluster}")
        return self.heap_offset + (cluster - 2) * self.cluster_size

    def fat_next(self, cluster: int) -> int:
        offset = self.fat_offset + cluster * 4
        if offset + 4 > self.fat_offset + self.fat_length:
            raise ValueError("FAT entry exceeds the exFAT FAT bounds")
        return struct.unpack("<I", self._read_at(offset, 4))[0]

    def chain(self, first: int, count: int | None = None, *, no_fat_chain=False) -> list[int]:
        if first < 2 or first >= self.cluster_count + 2:
            raise ValueError(f"Invalid first cluster: {first}")
        if count is not None and (count < 1 or count > self.cluster_count):
            raise ValueError("Invalid exFAT cluster-chain length")
        if no_fat_chain:
            total = count if count is not None else self.cluster_count
            if first + total > self.cluster_count + 2:
                raise ValueError("Contiguous exFAT cluster range exceeds the heap")
            return list(range(first, first + total))
        result = []
        seen = set()
        current = first
        while count is None or len(result) < count:
            if current in seen or not 2 <= current < self.cluster_count + 2:
                raise ValueError("Invalid or cyclic exFAT FAT chain")
            seen.add(current)
            result.append(current)
            following = self.fat_next(current)
            if following >= 0xFFFFFFF8:
                break
            if following in {0, 0xFFFFFFF7} or following >= 0xFFFFFFF0:
                raise ValueError("Invalid exFAT FAT link")
            current = following
        if count is not None and len(result) != count:
            raise ValueError("exFAT FAT chain is shorter than the file length")
        return result

    def stream_bytes(self, first: int, length: int, flags: int) -> bytes:
        if length < 0 or length > self.volume_length:
            raise ValueError("Invalid exFAT stream length")
        if length == 0:
            return b""
        count = (length + self.cluster_size - 1) // self.cluster_size
        clusters = self.chain(first, count, no_fat_chain=bool(flags & 0x02))
        result = bytearray()
        remaining = length
        for cluster in clusters:
            amount = min(remaining, self.cluster_size)
            result.extend(self._read_at(self.cluster_offset(cluster), amount))
            remaining -= amount
        return bytes(result)

    def stream_sha256(self, first: int, length: int, flags: int) -> str:
        digest = sha256()
        if length == 0:
            return digest.hexdigest()
        count = (length + self.cluster_size - 1) // self.cluster_size
        clusters = self.chain(first, count, no_fat_chain=bool(flags & 0x02))
        remaining = length
        for cluster in clusters:
            amount = min(remaining, self.cluster_size)
            digest.update(self._read_at(self.cluster_offset(cluster), amount))
            remaining -= amount
        return digest.hexdigest()

    def audit(self, manifest_path: Path | None = None) -> dict:
        dirs = {""}
        files = {}
        guid = None
        label = None

        def walk(directory: str, first: int, length: int | None, flags: int, depth: int):
            nonlocal guid, label
            if depth > 64:
                raise ValueError("exFAT directory nesting exceeds the supported limit")
            if length is None:
                clusters = self.chain(first)
                data = b"".join(self._read_at(self.cluster_offset(c), self.cluster_size)
                                 for c in clusters)
            else:
                data = self.stream_bytes(first, length, flags)
            position = 0
            while position + 32 <= len(data):
                primary = data[position:position + 32]
                kind = primary[0]
                if kind == 0:
                    break
                if not kind & 0x80:
                    position += 32
                    continue
                if kind == 0x83:
                    count = primary[1]
                    encoded = primary[2:2 + count * 2]
                    label = encoded.decode("utf-16-le", errors="strict")
                    position += 32
                    continue
                if kind == 0xA0:
                    try:
                        guid = str(uuid.UUID(bytes_le=primary[6:22]))
                    except ValueError as error:
                        raise ValueError("Malformed exFAT volume GUID") from error
                    position += 32
                    continue
                if kind != 0x85:
                    position += 32
                    continue
                secondary_count = primary[1]
                end = position + (secondary_count + 1) * 32
                if secondary_count < 2 or end > len(data):
                    raise ValueError("Truncated exFAT file entry set")
                entries = [data[p:p + 32] for p in range(position + 32, end, 32)]
                streams = [entry for entry in entries if entry[0] == 0xC0]
                names = [entry for entry in entries if entry[0] == 0xC1]
                if len(streams) != 1 or not names:
                    raise ValueError("Invalid exFAT stream or filename entry set")
                stream = streams[0]
                name_length = stream[3]
                encoded_name = b"".join(entry[2:32] for entry in names)[:name_length * 2]
                name = encoded_name.decode("utf-16-le", errors="strict")
                if not name or name in {".", ".."} or "/" in name or "\\" in name:
                    raise ValueError("Unsafe name in exFAT directory")
                relative = f"{directory}/{name}" if directory else name
                if relative.casefold() in {key.casefold() for key in (*dirs, *files)}:
                    raise ValueError(f"Duplicate exFAT path: {relative}")
                attributes = struct.unpack_from("<H", primary, 4)[0]
                first_cluster = struct.unpack_from("<I", stream, 20)[0]
                valid_length = struct.unpack_from("<Q", stream, 8)[0]
                data_length = struct.unpack_from("<Q", stream, 24)[0]
                stream_flags = stream[1]
                if valid_length > data_length:
                    raise ValueError(f"Invalid valid-data length: {relative}")
                if attributes & 0x10:
                    dirs.add(relative)
                    if data_length:
                        walk(relative, first_cluster, data_length, stream_flags, depth + 1)
                else:
                    checksum = self.stream_sha256(first_cluster, data_length, stream_flags)
                    files[relative] = {"size": data_length, "sha256": checksum}
                position = end

        walk("", self.root_cluster, None, 0, 0)
        result = {
            "volume_bytes": self.volume_length,
            "bytes_per_sector": self.bytes_per_sector,
            "cluster_bytes": self.cluster_size,
            "label": label,
            "volume_guid": guid,
            "directories": sorted(dirs),
            "files": files,
        }
        if manifest_path:
            manifest = json.loads(Path(manifest_path).read_text(encoding="utf-8"))
            expected = {entry["path"]: {"size": entry["size"], "sha256": entry["sha256"]}
                        for entry in manifest.get("files", [])}
            if files != expected:
                missing = sorted(set(expected) - set(files))
                extra = sorted(set(files) - set(expected))
                changed = sorted(path for path in set(files) & set(expected)
                                 if files[path] != expected[path])
                raise ValueError(f"Runtime inventory mismatch; missing={missing}, extra={extra}, changed={changed}")
        return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    audit = ExfatAudit(args.image)
    try:
        result = audit.audit(args.manifest)
    finally:
        audit.close()
    encoded = json.dumps(result, sort_keys=True, indent=2) + "\n"
    if args.output:
        args.output.write_text(encoded, encoding="utf-8")
    else:
        print(encoded, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
