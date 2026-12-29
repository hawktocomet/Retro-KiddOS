#!/usr/bin/env bash
# Build a Green development image and a non-destructive Media Manager update.
set -Eeuo pipefail
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "$HERE/../.." && pwd)"
WORKSPACE="${KIDDOS_BUILD_WORKSPACE:-$ROOT/../Build-Workspace}"
OUT="$(realpath -m -- "${1:-$WORKSPACE/release-output-$(date +%Y%m%d-%H%M%S)}")"
# Reuse the already-supported portable exporter without switching checkouts.
EXPORT_REF=refs/remotes/origin/feat/windows-media-manager-card-support
git -C "$ROOT" rev-parse --verify "$EXPORT_REF^{commit}" >/dev/null
TEMP="$(mktemp -d)"
trap 'rm -rf -- "$TEMP"' EXIT
git -C "$ROOT" archive "$EXPORT_REF" \
    tools/release-image/export-update-bundle.sh \
    tools/kiddos_os_bundle.py tools/kiddos_card.py | tar -xf - -C "$TEMP"
KIDDOS_TEST_GAME_OVERLAY=1 bash "$HERE/build.sh" "$OUT"
bash "$TEMP/tools/release-image/export-update-bundle.sh" \
    "$OUT/kiddos-os.img" "$OUT/kiddos-os-update.zip"
echo "Choose Update OS (not Flash/Provision) in Media Manager:"
echo "$OUT/kiddos-os-update.zip"
