#!/usr/bin/env bash
# Read a completed image (never a physical device) and export Windows-compatible update files.
set -Eeuo pipefail
if [[ $# != 2 || ! -f "$1" ]]; then
  echo "Usage: bash $0 <kiddos-os.img> <kiddos-os-update.zip>" >&2
  exit 2
fi
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
IMAGE="$(realpath -- "$1")"
OUTPUT="$(realpath -m -- "$2")"
if [[ -e "$OUTPUT" ]]; then echo "Output already exists: $OUTPUT" >&2; exit 2; fi
WORK="$(mktemp -d)"
LOOP=""
mkdir "$WORK/boot" "$WORK/games"
cleanup() {
  set +e
  if mountpoint -q "$WORK/games"; then sudo umount "$WORK/games" || return; fi
  if mountpoint -q "$WORK/boot"; then sudo umount "$WORK/boot" || return; fi
  if [[ -n "$LOOP" ]]; then sudo losetup -d "$LOOP"; fi
  rmdir "$WORK/boot" "$WORK/games" "$WORK"
}
trap cleanup EXIT
LOOP="$(sudo losetup --read-only --find --partscan --show "$IMAGE")"
[[ "$(sudo blkid -s LABEL -o value "${LOOP}p1")" == RETROPIXEL ]]
[[ "$(sudo blkid -s LABEL -o value "${LOOP}p3")" == GAMES ]]
sudo mount -o ro "${LOOP}p1" "$WORK/boot"
sudo mount -o ro "${LOOP}p3" "$WORK/games"
python3 "$SCRIPT_DIR/../kiddos_os_bundle.py" "$WORK/boot" "$WORK/games" "$OUTPUT"
echo "Exported $OUTPUT"
