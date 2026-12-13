#!/usr/bin/env bash
set -Eeuo pipefail

DISK="${1:?usage: sudo $0 /dev/disk/by-id/mmc-SU08G_0x237f9ad1 NEW_OUTPUT_DIRECTORY}"
OUTPUT="${2:?usage: sudo $0 /dev/disk/by-id/mmc-SU08G_0x237f9ad1 NEW_OUTPUT_DIRECTORY}"

[[ -b "$DISK" ]] || { echo 'not a block device' >&2; exit 2; }
DISK_PATH="$(readlink -e -- "$DISK")"
[[ "$DISK_PATH" == /dev/mmcblk* ]] || {
    echo 'refusing any device outside the verified removable MMC card path' >&2
    exit 3
}
KERNEL_NAME="$(basename -- "$DISK_PATH")"
[[ -r "/sys/block/$KERNEL_NAME/device/serial" && \
   -r "/sys/block/$KERNEL_NAME/device/cid" ]] || {
    echo 'MMC identity could not be verified; refusing to read' >&2
    exit 3
}
[[ "$(cat "/sys/block/$KERNEL_NAME/device/serial")" == '0x237f9ad1' && \
   "$(cat "/sys/block/$KERNEL_NAME/device/cid")" == '035344535530384780237f9ad100ba01' ]] || {
    echo 'MMC serial or CID mismatch; refusing to read' >&2
    exit 3
}
[[ "$(blockdev --getsize64 "$DISK_PATH")" == '7948206080' ]] || {
    echo 'MMC capacity mismatch; refusing to read' >&2
    exit 3
}

BOOT="${DISK_PATH}p1"
STORAGE="${DISK_PATH}p2"
[[ -b "$BOOT" && -b "$STORAGE" ]] || {
    echo 'expected boot and storage partitions were not found' >&2
    exit 3
}
[[ "$(blkid -p -s LABEL -o value "$BOOT")" == RETROPIXEL && \
   "$(blkid -p -s TYPE -o value "$BOOT")" == vfat && \
   "$(blkid -p -s UUID -o value "$BOOT")" == '1212-3801' ]] || {
    echo 'RETROPIXEL identity mismatch; refusing to read' >&2
    exit 3
}
[[ "$(blkid -p -s LABEL -o value "$STORAGE")" == STORAGE && \
   "$(blkid -p -s TYPE -o value "$STORAGE")" == ext4 && \
   "$(blkid -p -s UUID -o value "$STORAGE")" == \
   '66a1cba6-bd6c-4d85-8545-c508246ae2ee' ]] || {
    echo 'STORAGE identity mismatch; refusing to read' >&2
    exit 3
}

for PARTITION in "$BOOT" "$STORAGE"; do
    while IFS= read -r OPTIONS; do
        case ",$OPTIONS," in
            *,rw,*) echo "partition is mounted writable: $PARTITION" >&2; exit 3 ;;
        esac
    done < <(findmnt -rn -S "$PARTITION" -o OPTIONS)
done

[[ ! -e "$OUTPUT" && ! -L "$OUTPUT" ]] || {
    echo 'refusing to reuse an existing evidence directory' >&2
    exit 2
}
mkdir -p "$OUTPUT/boot-fat" "$OUTPUT/storage"
chmod 700 "$OUTPUT" "$OUTPUT/boot-fat" "$OUTPUT/storage"

MTOOLSRC_FILE="$(mktemp)"
trap 'rm -f "$MTOOLSRC_FILE"' EXIT
printf 'mtools_skip_check=1\ndrive x: file="%s"\n' "$BOOT" > "$MTOOLSRC_FILE"
if MTOOLSRC="$MTOOLSRC_FILE" mdir x:KIDDOS-DIAGNOSTICS >/dev/null 2>&1; then
    MTOOLSRC="$MTOOLSRC_FILE" mcopy -s x:KIDDOS-DIAGNOSTICS "$OUTPUT/boot-fat/"
else
    echo 'No FAT boot diagnostics were recorded.' > "$OUTPUT/boot-fat/NOT-RECORDED.txt"
fi

# debugfs defaults to read-only mode and does not replay the ext4 journal.
if ! debugfs -R "rdump /.kiddos-diagnostics $OUTPUT/storage" "$STORAGE" \
        > "$OUTPUT/storage/debugfs-status.txt" 2>&1; then
    echo 'Persistent KiddOS diagnostics were unavailable.' \
        >> "$OUTPUT/storage/debugfs-status.txt"
fi

echo "Credential-filtered boot diagnostics copied to: $OUTPUT"
echo 'The source card was read only; no journal, media files, or Wi-Fi configuration was copied.'
