#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    echo "Usage: $0 <path/to/kiddos-os.img> <target-sd-device> [--no-backup]" >&2
    exit 1
fi

IMAGE_PATH="$1"
TARGET_DEV="$2"
DO_BACKUP=1
if [ "${3:-}" = "--no-backup" ]; then
    DO_BACKUP=0
fi

if [ ! -f "$IMAGE_PATH" ]; then
    echo "ERROR: Image not found: $IMAGE_PATH" >&2
    exit 1
fi

if [ ! -b "$TARGET_DEV" ]; then
    echo "ERROR: Target block device not found: $TARGET_DEV" >&2
    exit 1
fi

if [[ "$TARGET_DEV" == *[0-9] ]]; then
    PART_PREFIX="${TARGET_DEV}p"
else
    PART_PREFIX="${TARGET_DEV}"
fi

P1="${PART_PREFIX}1"
P2="${PART_PREFIX}2"
P3="${PART_PREFIX}3"

if [ ! -b "$P1" ] || [ ! -b "$P2" ] || [ ! -b "$P3" ]; then
    echo "ERROR: $TARGET_DEV does not have KiddOS 3-partition layout ($P1, $P2, $P3)." >&2
    echo "Use flash-sd.sh for initial installation on a blank SD card." >&2
    exit 1
fi

IMG_LOOP=""
WORK_DIR=$(mktemp -d /tmp/kiddos-os-update.XXXXXX)
cleanup() {
    set +e
    for m in "$WORK_DIR/img-p1" "$WORK_DIR/img-p3" "$WORK_DIR/sd-p1" "$WORK_DIR/sd-p2" "$WORK_DIR/sd-p3"; do
        if mountpoint -q "$m" 2>/dev/null; then
            sudo umount "$m"
        fi
    done
    if [ -n "$IMG_LOOP" ]; then
        sudo losetup -d "$IMG_LOOP" 2>/dev/null
    fi
    rm -rf "$WORK_DIR"
}
trap cleanup EXIT

mkdir -p "$WORK_DIR/img-p1" "$WORK_DIR/img-p3" "$WORK_DIR/sd-p1" "$WORK_DIR/sd-p2" "$WORK_DIR/sd-p3"

echo "=== [1/4] Unmounting any active SD card partitions on $TARGET_DEV ==="
for p in "$P1" "$P2" "$P3"; do
    if mountpoint -q "$(lsblk -no MOUNTPOINT "$p" 2>/dev/null | head -n 1)" 2>/dev/null; then
        sudo umount "$p"
    fi
done

echo "=== [2/4] Mounting new KiddOS OS image and target SD partitions ==="
IMG_LOOP=$(sudo losetup -fP --show --read-only "$IMAGE_PATH")
sudo partprobe "$IMG_LOOP" 2>/dev/null || true
sleep 0.5

sudo mount -o ro "${IMG_LOOP}p1" "$WORK_DIR/img-p1"
sudo mount -o ro "${IMG_LOOP}p3" "$WORK_DIR/img-p3"
sudo mount "$P1" "$WORK_DIR/sd-p1"
sudo mount -o ro "$P2" "$WORK_DIR/sd-p2"
sudo mount "$P3" "$WORK_DIR/sd-p3"

if [ ! -d "$WORK_DIR/img-p3/.kiddos" ]; then
    echo "ERROR: Source image is missing .kiddos runtime directory on partition 3." >&2
    exit 1
fi

if [ "$DO_BACKUP" -eq 1 ]; then
    BACKUP_DIR="${HOME}/KiddOS-Backups"
    mkdir -p "$BACKUP_DIR"
    STAMP=$(date +%Y%m%d-%H%M%S)
    BACKUP_FILE="$BACKUP_DIR/kiddos-storage-backup-${STAMP}.tar.gz"
    echo "=== [3/4] Backing up saves, watch progress & settings to $BACKUP_FILE ==="
    sudo tar -czf "$BACKUP_FILE" -C "$WORK_DIR/sd-p2" .
    sudo chown "$(id -u):$(id -g)" "$BACKUP_FILE"
else
    echo "=== [3/4] Skipping STORAGE backup (--no-backup) ==="
fi

echo "=== [4/4] Updating RETROPIXEL OS (p1) and .kiddos runtime (p3) in place ==="
sudo cp -f "$WORK_DIR/img-p1/KERNEL" "$WORK_DIR/sd-p1/KERNEL"
sudo cp -f "$WORK_DIR/img-p1/SYSTEM" "$WORK_DIR/sd-p1/SYSTEM"
if [ -f "$WORK_DIR/img-p1/dtb.img" ]; then
    sudo cp -f "$WORK_DIR/img-p1/dtb.img" "$WORK_DIR/sd-p1/dtb.img"
fi
if [ -d "$WORK_DIR/img-p1/extlinux" ]; then
    sudo mkdir -p "$WORK_DIR/sd-p1/extlinux"
    sudo cp -rf "$WORK_DIR/img-p1/extlinux/." "$WORK_DIR/sd-p1/extlinux/"
fi

# Replace .kiddos runtime cleanly while preserving movies/, tvshows/, music/, and ROMs
sudo rm -rf "$WORK_DIR/sd-p3/.kiddos.new" "$WORK_DIR/sd-p3/.kiddos.old"
sudo cp -r "$WORK_DIR/img-p3/.kiddos" "$WORK_DIR/sd-p3/.kiddos.new"
if [ -d "$WORK_DIR/sd-p3/.kiddos" ]; then
    sudo mv "$WORK_DIR/sd-p3/.kiddos" "$WORK_DIR/sd-p3/.kiddos.old"
fi
sudo mv "$WORK_DIR/sd-p3/.kiddos.new" "$WORK_DIR/sd-p3/.kiddos"
sudo rm -rf "$WORK_DIR/sd-p3/.kiddos.old"

echo "Flushing writes to SD card..."
sudo sync
echo "SUCCESS: KiddOS OS updated on $TARGET_DEV! Saves, watch progress, PIN, and media preserved."
