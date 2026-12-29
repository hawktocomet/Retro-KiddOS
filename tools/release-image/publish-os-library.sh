#!/usr/bin/env bash
# Publish a validated full KiddOS image and its matching Windows update ZIP.
set -Eeuo pipefail
if [[ $# != 2 || ! -f "$1" || ! -d "$2" ]]; then
  echo "Usage: bash $0 <validated-kiddos-os.img> <KiddOS Media directory>" >&2
  exit 2
fi
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
IMAGE="$(realpath -- "$1")"
LIBRARY="$(realpath -- "$2")"
if [[ "$IMAGE" == "$LIBRARY/kiddos-os.img" ]]; then
  echo "Choose the original local build image, not the published library copy." >&2
  exit 2
fi
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}"
mkdir -p -- "$CACHE"
LOCAL="$(mktemp -d "$CACHE/kiddos-os-publish.XXXXXX")"
REMOTE=""
cleanup() {
  rm -f -- "$LOCAL/kiddos-os-update.zip"
  rmdir -- "$LOCAL"
  if [[ -n "$REMOTE" ]]; then
    rm -f -- "$REMOTE/kiddos-os.img" "$REMOTE/kiddos-os-update.zip"
    rmdir -- "$REMOTE"
  fi
}
trap cleanup EXIT
bash "$SCRIPT_DIR/export-update-bundle.sh" "$IMAGE" "$LOCAL/kiddos-os-update.zip"
REMOTE="$(mktemp -d "$LIBRARY/.kiddos-os-publish.XXXXXX")"
# Explicit buffered copies work across both CIFS and GVFS. Verify readback before publishing.
for name in kiddos-os.img kiddos-os-update.zip; do
  if [[ "$name" == kiddos-os.img ]]; then SOURCE="$IMAGE"; else SOURCE="$LOCAL/$name"; fi
  echo "Copying $name to shared library..."
  dd if="$SOURCE" of="$REMOTE/$name" bs=4M status=progress
  echo "Verifying $name..."
  EXPECTED="$(sha256sum -- "$SOURCE" | cut -d ' ' -f1)"
  ACTUAL="$(sha256sum -- "$REMOTE/$name" | cut -d ' ' -f1)"
  [[ "$EXPECTED" == "$ACTUAL" ]] || { echo "Checksum mismatch: $name" >&2; exit 1; }
done
# Both complete files are verified before replacing either old file.
mv -f -- "$REMOTE/kiddos-os.img" "$LIBRARY/kiddos-os.img"
mv -f -- "$REMOTE/kiddos-os-update.zip" "$LIBRARY/kiddos-os-update.zip"
echo "Published $LIBRARY/kiddos-os.img and kiddos-os-update.zip"
