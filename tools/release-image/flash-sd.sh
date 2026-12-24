#!/usr/bin/env bash
set -Eeuo pipefail

IMAGE="${1:?usage: $0 PATH_TO_IMAGE /dev/mmcblk0}"
TARGET="${2:?usage: $0 PATH_TO_IMAGE /dev/mmcblk0}"

[[ -f "$IMAGE" ]] || { echo "Image not found: $IMAGE" >&2; exit 2; }
[[ -b "$TARGET" ]] || { echo "Block device not found: $TARGET" >&2; exit 2; }

echo "=== Target Device Verification ==="
lsblk -o NAME,SERIAL,MODEL,SIZE,TYPE,MOUNTPOINTS "$TARGET"
echo ""
read -r -p "Type YES in all caps to overwrite $TARGET completely: " CONFIRM
[[ "$CONFIRM" == "YES" ]] || { echo "Aborted."; exit 1; }

echo "=== [1/4] Unmounting any mounted partitions on $TARGET ==="
sudo umount "${TARGET}"* 2>/dev/null || true

echo "=== [2/4] Writing image to $TARGET ==="
sudo dd if="$IMAGE" of="$TARGET" bs=4M conv=fsync status=progress
sudo blockdev --flushbufs "$TARGET"

echo "=== [3/4] Verifying SHA-256 readback ==="
IMG_BYTES=$(stat -c '%s' "$IMAGE")
EXPECTED_SHA=$(sha256sum "$IMAGE" | awk '{print $1}')
ACTUAL_SHA=$(sudo head -c "$IMG_BYTES" "$TARGET" | sha256sum | awk '{print $1}')
echo "Expected: $EXPECTED_SHA"
echo "Actual:   $ACTUAL_SHA"
[[ "$EXPECTED_SHA" == "$ACTUAL_SHA" ]] || { echo "SHA-256 verification FAILED!" >&2; exit 3; }

echo "=== [4/4] Expanding GAMES partition (p3) on host if card > 8 GB ==="
sudo partprobe "$TARGET"
sleep 1
sudo umount "${TARGET}"* 2>/dev/null || true
PART3="${TARGET}p3"
[[ -b "$PART3" ]] || PART3="${TARGET}3"

DISK_BYTES=$(sudo blockdev --getsize64 "$TARGET")
if (( DISK_BYTES > 8589934592 )); then
    BACKUP_DIR=$(mktemp -d /tmp/kiddos-games-backup.XXXXXX)
    MNT_DIR=$(mktemp -d /tmp/kiddos-games-mnt.XXXXXX)
    cleanup() {
        sudo umount "$MNT_DIR" 2>/dev/null || true
        sudo rm -rf "$BACKUP_DIR" "$MNT_DIR"
    }
    trap cleanup EXIT

    echo "Backing up GAMES runtime files (.kiddos & .kiddos-ui-assets)..."
    sudo mount -o ro "$PART3" "$MNT_DIR"
    sudo cp -a "$MNT_DIR/." "$BACKUP_DIR/"
    sudo umount "$MNT_DIR"

    echo "Resizing partition 3 to fill entire SD card..."
    sudo parted -s "$TARGET" resizepart 3 100%
    sudo partprobe "$TARGET"
    sleep 1

    echo "Formatting expanded GAMES partition as exFAT (128 KiB clusters)..."
    sudo mkfs.exfat -F -L GAMES -c 128K "$PART3"

    echo "Restoring GAMES runtime files and catalog directories..."
    sudo mount "$PART3" "$MNT_DIR"
    sudo cp -a "$BACKUP_DIR/." "$MNT_DIR/"
    sync
    sudo umount "$MNT_DIR"
    sudo fsck.exfat -n "$PART3"
    echo "GAMES partition expanded and verified!"
else
    echo "Card is ~8 GB; no partition expansion needed."
fi

sync
sudo umount "${TARGET}"* 2>/dev/null || true
echo "========================================================"
echo "SUCCESS! $TARGET is ready for first boot on the handheld."
echo "========================================================"
