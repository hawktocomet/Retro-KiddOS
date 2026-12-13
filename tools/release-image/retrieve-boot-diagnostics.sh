#!/usr/bin/env bash
set -Eeuo pipefail

DISK="${1:?usage: sudo $0 WHOLE_DISK OUTPUT_DIRECTORY}"
OUTPUT="${2:?usage: sudo $0 WHOLE_DISK OUTPUT_DIRECTORY}"
BOOT_UUID=1212-3801
STORAGE_UUID=66a1cba6-bd6c-4d85-8545-c508246ae2ee

[[ -b "$DISK" ]] || { echo "not a block device: $DISK" >&2; exit 2; }
[[ "$(lsblk -dn -o TYPE -- "$DISK")" == disk ]] || {
    echo "provide the whole SD card device, not a partition: $DISK" >&2; exit 2;
}
python3 - "$DISK" <<'PY'
import json
import subprocess
import sys

disk = sys.argv[1]
card_sectors = int(subprocess.check_output(["blockdev", "--getsz", disk], text=True))
if not 8_421_376 <= card_sectors <= 0xFFFFFFFF:
    raise SystemExit("card capacity is outside the supported KiddOS MBR range; refusing to read")
table = json.loads(subprocess.check_output(["sfdisk", "--json", sys.argv[1]], text=True))["partitiontable"]
actual = [(p.get("start"), p.get("size"), p.get("type", "").lower(),
           bool(p.get("bootable"))) for p in table.get("partitions", [])]
expected_prefix = [(32768, 4194304, "c", True)]
if len(actual) not in (2, 3):
    raise SystemExit("partition geometry mismatch; refusing to read this device")
if (table.get("label"), table.get("id", "").lower(), table.get("sectorsize")) != \
        ("dos", "0xc2d0771b", 512) or actual[0] != expected_prefix[0]:
    raise SystemExit("partition geometry mismatch; refusing to read this device")
if actual[1][0] != 4227072 or actual[1][2:] != ("83", False) or \
        actual[1][1] not in (1048576, 2064385):
    raise SystemExit("STORAGE geometry mismatch; refusing to read this device")
if len(actual) == 2:
    if actual[1][1] not in (1048576, 2064385):
        raise SystemExit("STORAGE geometry is outside the first-boot transaction; refusing to read")
else:
    if actual[1][1] != 2064385 or actual[2] != \
            (6324224, card_sectors - 6324224, "7", False):
        raise SystemExit("GAMES geometry mismatch; refusing to read this device")
PY

part_for() {
    local suffix="$1"
    if [[ "$DISK" =~ [0-9]$ ]]; then printf '%sp%s' "$DISK" "$suffix";
    else printf '%s%s' "$DISK" "$suffix"; fi
}

BOOT="$(part_for 1)"
STORAGE="$(part_for 2)"
[[ -b "$BOOT" && -b "$STORAGE" ]] || { echo 'expected first two partitions were not found' >&2; exit 2; }
BOOT_INFO="$(blkid -p -o export -- "$BOOT")"
STORAGE_INFO="$(blkid -p -o export -- "$STORAGE" 2>&1 || true)"
grep -Fxq "UUID=$BOOT_UUID" <<<"$BOOT_INFO" || {
    echo "RETROPIXEL partition UUID mismatch; refusing to read this device" >&2; exit 3;
}
grep -Fxq 'TYPE=vfat' <<<"$BOOT_INFO" || {
    echo "RETROPIXEL partition is not FAT32; refusing to read this device" >&2; exit 3;
}

[[ ! -e "$OUTPUT" && ! -L "$OUTPUT" ]] || {
    echo "refusing to reuse an existing evidence directory: $OUTPUT" >&2; exit 2;
}
mkdir -p "$OUTPUT/boot-fat" "$OUTPUT/storage"
chmod 700 "$OUTPUT" "$OUTPUT/boot-fat" "$OUTPUT/storage"
MTOOLSRC_FILE="$(mktemp)"
trap 'rm -f "$MTOOLSRC_FILE"' EXIT
printf 'mtools_skip_check=1\ndrive x: file="%s"\n' "$BOOT" >"$MTOOLSRC_FILE"

if MTOOLSRC="$MTOOLSRC_FILE" mdir x:KIDDOS-DIAGNOSTICS >/dev/null 2>&1; then
    MTOOLSRC="$MTOOLSRC_FILE" mcopy -s x:KIDDOS-DIAGNOSTICS "$OUTPUT/boot-fat/"
else
    echo 'No initramfs/systemd FAT fallback directory was recorded.' | tee "$OUTPUT/boot-fat/NOT-RECORDED.txt"
fi

if grep -Fxq 'TYPE=ext4' <<<"$STORAGE_INFO" && \
   grep -Fxq "UUID=$STORAGE_UUID" <<<"$STORAGE_INFO"; then
    if ! debugfs -R "rdump /.kiddos-diagnostics $OUTPUT/storage" "$STORAGE" \
            >"$OUTPUT/storage/debugfs-diagnostics.txt" 2>&1; then
        echo 'STORAGE is readable, but its KiddOS diagnostic directory could not be extracted.' \
            | tee -a "$OUTPUT/storage/debugfs-diagnostics.txt"
    fi
    if ! debugfs -R "rdump /.cache/log/journal $OUTPUT/journal" "$STORAGE" \
            >"$OUTPUT/storage/debugfs-journal.txt" 2>&1; then
        echo 'Persistent journal was unavailable or could not be extracted.' \
            | tee -a "$OUTPUT/storage/debugfs-journal.txt"
    fi
    debugfs -R "dump /init.log $OUTPUT/storage/init.log" "$STORAGE" \
        >>"$OUTPUT/storage/debugfs-diagnostics.txt" 2>&1 || true
else
    printf 'STORAGE is unavailable or has the wrong filesystem identifier.\n%s\n' \
        "$STORAGE_INFO" | tee "$OUTPUT/storage/STATUS.txt"
    printf 'Initramfs is designed to save its failure log to the RETROPIXEL FAT partition.\n' \
        | tee -a "$OUTPUT/storage/STATUS.txt"
fi

echo "Diagnostic evidence copied to: $OUTPUT"
echo 'The card was read without mounting or filesystem repair.'
chown -R "${SUDO_UID:-$(id -u)}:${SUDO_GID:-$(id -g)}" "$OUTPUT"
