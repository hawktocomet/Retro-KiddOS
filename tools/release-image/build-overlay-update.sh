#!/usr/bin/env bash
# Build the normal Green image, including the default-on gameplay overlay,
# and export a non-destructive Media Manager update.
set -Eeuo pipefail
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "$HERE/../.." && pwd)"
WORKSPACE="${KIDDOS_BUILD_WORKSPACE:-$ROOT/../Build-Workspace}"
OUT="$(realpath -m -- "${1:-$WORKSPACE/release-output-$(date +%Y%m%d-%H%M%S)}")"
bash "$HERE/build.sh" "$OUT"
bash "$HERE/export-update-bundle.sh" \
    "$OUT/kiddos-os.img" "$OUT/kiddos-os-update.zip"
echo "Choose Update OS (not Flash/Provision) in Media Manager:"
echo "$OUT/kiddos-os-update.zip"
