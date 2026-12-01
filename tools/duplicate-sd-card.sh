#!/usr/bin/env bash
#
# Clone a complete Retro Pixel Pocket SD card to another card.
# This is intentionally destructive to the destination device.
#
set -Eeuo pipefail

usage() {
    cat <<'EOF'
Retro KiddOS SD-card duplicator

Usage:
  sudo bash ./tools/duplicate-sd-card.sh SOURCE_DISK DESTINATION_DISK

Example:
  sudo ./tools/duplicate-sd-card.sh /dev/sdb /dev/sdc

Pass whole disks (for example /dev/sdb), never partitions (such as /dev/sdb1).
The destination will be overwritten sector-for-sector. Its existing contents
will be destroyed. Both cards must be unmounted. The destination must be at
least as large as the source.

The script performs a byte-for-byte verification after cloning.
EOF
}

die() {
    printf 'ERROR: %s\n' "$*" >&2
    exit 1
}

[[ $# -eq 2 ]] || { usage; exit 2; }
(( EUID == 0 )) || die "Run with sudo so the disk can be read and written."

for command in lsblk blockdev dd cmp findmnt readlink swapon grep; do
    command -v "$command" >/dev/null 2>&1 ||
        die "Required command not found: $command"
done

source_arg=$1
destination_arg=$2

[[ -b "$source_arg" ]] || die "Source is not a block device: $source_arg"
[[ -b "$destination_arg" ]] || die "Destination is not a block device: $destination_arg"

source_disk=$(readlink -f -- "$source_arg")
destination_disk=$(readlink -f -- "$destination_arg")

[[ "$source_disk" != "$destination_disk" ]] ||
    die "Source and destination resolve to the same device."

source_type=$(lsblk -dnro TYPE "$source_disk")
destination_type=$(lsblk -dnro TYPE "$destination_disk")
[[ "$source_type" == "disk" ]] ||
    die "Source must be a whole disk, not a partition or mapped volume."
[[ "$destination_type" == "disk" ]] ||
    die "Destination must be a whole disk, not a partition or mapped volume."

source_major_minor=$(lsblk -dnro MAJ:MIN "$source_disk")
destination_major_minor=$(lsblk -dnro MAJ:MIN "$destination_disk")
[[ "$source_major_minor" != "$destination_major_minor" ]] ||
    die "Source and destination identify the same underlying block device."

check_unmounted() {
    local disk=$1 label=$2 node
    while IFS= read -r node; do
        [[ -b "$node" ]] || continue
        if findmnt -rn -S "$node" >/dev/null 2>&1; then
            die "$label has a mounted filesystem ($node). Unmount it first."
        fi
        if swapon --noheadings --raw --show=NAME 2>/dev/null |
            grep -Fxq -- "$node"; then
            die "$label has active swap on $node. Disable it first."
        fi
    done < <(lsblk -nrpo NAME "$disk")
}

check_unmounted "$source_disk" "Source"
check_unmounted "$destination_disk" "Destination"

source_bytes=$(blockdev --getsize64 "$source_disk")
destination_bytes=$(blockdev --getsize64 "$destination_disk")
(( destination_bytes >= source_bytes )) ||
    die "Destination is smaller ($destination_bytes bytes) than source ($source_bytes bytes)."

printf '\nSOURCE (read-only):\n'
lsblk -d -o NAME,SIZE,MODEL,SERIAL,TRAN "$source_disk"
printf '\nDESTINATION (WILL BE ERASED):\n'
lsblk -d -o NAME,SIZE,MODEL,SERIAL,TRAN "$destination_disk"
printf '\nSource bytes:      %s\nDestination bytes: %s\n' \
    "$source_bytes" "$destination_bytes"
printf '\nThis will overwrite every sector of %s with the contents of %s.\n' \
    "$destination_disk" "$source_disk"
printf 'Type the destination device path exactly to continue (%s): ' "$destination_arg"
IFS= read -r confirmation
[[ "$confirmation" == "$destination_arg" ]] ||
    die "Confirmation did not match. Nothing was written."

printf '\nCloning. Do not remove either card or close this terminal.\n'
dd if="$source_disk" of="$destination_disk" bs=16M iflag=fullblock \
    status=progress conv=fsync

sync
printf '\nVerifying the cloned bytes (this can take several minutes)...\n'
cmp -n "$source_bytes" "$source_disk" "$destination_disk" ||
    die "Verification FAILED. Keep both cards connected and investigate."

sync
printf '\nSUCCESS: destination matches the source for all %s bytes.\n' "$source_bytes"
if (( destination_bytes > source_bytes )); then
    printf 'NOTE: Destination is larger. Extra capacity is left unused; no partitions were resized.\n'
fi
printf 'You can now safely eject the destination card.\n'
