#!/usr/bin/env python3
"""Set deterministic FAT32 root-entry times for the repacked stock files."""

import os
import struct
import sys
import time


def read_u16(data, offset):
    return struct.unpack_from("<H", data, offset)[0]


def read_u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def main(path, epoch_text, base_offset=0, volume_size=None):
    epoch = int(epoch_text)
    base_offset = int(base_offset)
    volume_size = None if volume_size is None else int(volume_size)
    if base_offset < 0 or (volume_size is not None and volume_size < 512):
        raise SystemExit("invalid FAT volume offset or size")
    stamp = time.gmtime(epoch)
    if not 1980 <= stamp.tm_year <= 2107:
        raise SystemExit("timestamp is outside the FAT date range")
    fat_date = ((stamp.tm_year - 1980) << 9) | (stamp.tm_mon << 5) | stamp.tm_mday
    fat_time = (stamp.tm_hour << 11) | (stamp.tm_min << 5) | (stamp.tm_sec // 2)

    with open(path, "r+b", buffering=0) as image:
        image_size = os.fstat(image.fileno()).st_size
        if base_offset + 512 > image_size or (
                volume_size is not None and
                base_offset + volume_size > image_size):
            raise SystemExit("FAT volume extends beyond the image")
        image.seek(base_offset)
        boot = image.read(512)
        bytes_per_sector = read_u16(boot, 11)
        sectors_per_cluster = boot[13]
        reserved_sectors = read_u16(boot, 14)
        fat_count = boot[16]
        sectors_per_fat = read_u32(boot, 36)
        root_cluster = read_u32(boot, 44)
        backup_sector = read_u16(boot, 50)
        if (bytes_per_sector not in (512, 1024, 2048, 4096) or
                sectors_per_cluster == 0 or fat_count == 0 or
                sectors_per_fat == 0 or root_cluster < 2):
            raise SystemExit("input is not a valid FAT32 volume")
        if not 0 < backup_sector < reserved_sectors:
            raise SystemExit("invalid FAT32 backup boot sector")

        fat_offset = reserved_sectors * bytes_per_sector
        data_sector = reserved_sectors + fat_count * sectors_per_fat
        cluster_size = bytes_per_sector * sectors_per_cluster
        cluster = root_cluster
        visited = set()
        required = {
            b"RETROPIXEL ": "volume label",
            b"SYSTEM     ": "SYSTEM",
            b"SYSTEM  MD5": "SYSTEM.MD5",
        }
        found = set()

        while cluster < 0x0FFFFFF8:
            if cluster in visited:
                raise SystemExit("FAT32 root directory contains a loop")
            visited.add(cluster)
            cluster_offset = (data_sector + (cluster - 2) * sectors_per_cluster) * bytes_per_sector
            if volume_size is not None and cluster_offset + cluster_size > volume_size:
                raise SystemExit("FAT32 root directory exceeds the volume bounds")
            image.seek(base_offset + cluster_offset)
            directory = bytearray(image.read(cluster_size))
            if len(directory) != cluster_size:
                raise SystemExit("truncated FAT32 root directory")

            for offset in range(0, cluster_size, 32):
                entry = directory[offset:offset + 32]
                first = entry[0]
                if first == 0:
                    break
                if first == 0xE5 or entry[11] == 0x0F:
                    continue
                name = bytes(entry[0:11])
                attr = entry[11]
                label_match = bool(attr & 0x08) and name == b"RETROPIXEL "
                file_match = name in (b"SYSTEM     ", b"SYSTEM  MD5")
                if not label_match and not file_match:
                    continue

                found.add(name)
                struct.pack_into("<H", directory, offset + 14, fat_time)
                struct.pack_into("<H", directory, offset + 16, fat_date)
                struct.pack_into("<H", directory, offset + 18, fat_date)
                struct.pack_into("<H", directory, offset + 22, fat_time)
                struct.pack_into("<H", directory, offset + 24, fat_date)

            image.seek(base_offset + cluster_offset)
            if image.write(directory) != len(directory):
                raise SystemExit("short write while normalizing FAT directory")

            fat_entry_offset = fat_offset + cluster * 4
            if volume_size is not None and fat_entry_offset + 4 > volume_size:
                raise SystemExit("FAT32 chain entry exceeds the volume bounds")
            image.seek(base_offset + fat_entry_offset)
            next_cluster = read_u32(image.read(4), 0) & 0x0FFFFFFF
            if next_cluster >= 0x0FFFFFF8:
                break
            if next_cluster < 2:
                raise SystemExit("invalid FAT32 root directory chain")
            cluster = next_cluster

        missing = set(required) - found
        if missing:
            names = ", ".join(required[item] for item in sorted(missing))
            raise SystemExit("expected root directory entries missing: " + names)
        # The vendor image has different letter case in the FAT32 BPB and
        # directory labels. Keep both boot sectors consistent with the
        # verified root-directory entry so read-only fsck can pass.
        for sector in (0, backup_sector):
            sector_offset = base_offset + sector * bytes_per_sector
            image.seek(sector_offset)
            bpb = bytearray(image.read(512))
            if len(bpb) != 512 or bpb[510:512] != b"\x55\xaa" or bpb[66] != 0x29:
                raise SystemExit("invalid FAT32 extended boot record")
            if bytes(bpb[71:82]).upper() != b"RETROPIXEL ":
                raise SystemExit("unexpected FAT32 boot record label")
            bpb[71:82] = b"RETROPIXEL "
            image.seek(sector_offset)
            if image.write(bpb) != len(bpb):
                raise SystemExit("short write while normalizing FAT label")
        image.flush()
        os.fsync(image.fileno())


if __name__ == "__main__":
    if len(sys.argv) not in (3, 5):
        raise SystemExit(
            "usage: normalize-fat-timestamps.py FAT32_IMAGE EPOCH "
            "[VOLUME_OFFSET_BYTES VOLUME_SIZE_BYTES]"
        )
    offset = sys.argv[3] if len(sys.argv) == 5 else 0
    size = sys.argv[4] if len(sys.argv) == 5 else None
    main(sys.argv[1], sys.argv[2], offset, size)
