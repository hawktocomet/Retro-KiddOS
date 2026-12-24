#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
WORKSPACE="${KIDDOS_BUILD_WORKSPACE:-$ROOT/../Build-Workspace}"
INPUTS_DIR="${KIDDOS_FACTORY_INPUTS:-$HOME/kiddos-factory-inputs}"
OUTPUT_DIR="${1:-$WORKSPACE/release-output-$(date +%Y%m%d-%H%M%S)}"

STOCK_IMG="${KIDDOS_STOCK_IMAGE:-$INPUTS_DIR/RETRO-PIXEL-POCKET-V1.1.3.img}"
PWM_DTB="${KIDDOS_ACCEPTED_LINUX_DTB:-$INPUTS_DIR/candidate-pwm-owned-backlight-linux.dtb}"
AIRCRACK_KO="${KIDDOS_AIRCRACK_MODULE:-$INPUTS_DIR/8188eu.ko}"

for req in "$STOCK_IMG" "$PWM_DTB" "$AIRCRACK_KO"; do
    [[ -f "$req" ]] || { echo "Missing required firmware input: $req" >&2; exit 2; }
done

echo "=== [1/3] Compiling ARM64 kiddos-ui and retropixel-server from current tree ==="
KIDDOS_BUILD_WORKSPACE="$WORKSPACE" bash "$ROOT/device/working-ui/build-kiddos-ui.sh"
mkdir -p "$WORKSPACE/build/arm64/hardware-service"
make -C "$ROOT/device/hardware-service" \
    BUILD_DIR="$WORKSPACE/build/arm64/hardware-service" \
    CXX=aarch64-linux-gnu-g++ all

UI_BIN="${KIDDOS_ACCEPTED_UI:-$WORKSPACE/build/arm64/kiddos-ui}"
HW_BIN="${KIDDOS_ACCEPTED_HARDWARE:-$WORKSPACE/build/arm64/hardware-service/retropixel-server}"

echo "=== [2/3] Computing input hashes ==="
export KIDDOS_STOCK_IMAGE="$STOCK_IMG"
export KIDDOS_ACCEPTED_LINUX_DTB="$PWM_DTB"
export KIDDOS_AIRCRACK_MODULE="$AIRCRACK_KO"
export KIDDOS_ACCEPTED_UI="$UI_BIN"
export KIDDOS_ACCEPTED_HARDWARE="$HW_BIN"
export KIDDOS_BUILD_WORKSPACE="$WORKSPACE"

export KIDDOS_EXPECTED_UI_SHA256="$(sha256sum "$UI_BIN" | awk '{print $1}')"
export KIDDOS_EXPECTED_HARDWARE_SHA256="$(sha256sum "$HW_BIN" | awk '{print $1}')"
export KIDDOS_EXPECTED_DTB_SHA256="$(sha256sum "$PWM_DTB" | awk '{print $1}')"
export KIDDOS_EXPECTED_AIRCRACK_SHA256="$(sha256sum "$AIRCRACK_KO" | awk '{print $1}')"
export KIDDOS_EXPECTED_AIRCRACK_SRCVERSION="$(modinfo -F srcversion "$AIRCRACK_KO")"
export KIDDOS_EXPECTED_AIRCRACK_VERSION="$(modinfo -F version "$AIRCRACK_KO")"

echo "=== [3/3] Building 8 GB 3-partition owned-boot image ==="
python3 "$SCRIPT_DIR/build-owned-boot.py" "$OUTPUT_DIR" --development-intermediate

echo "========================================================"
echo "BUILD COMPLETE! Output directory: $OUTPUT_DIR"
ls -lh "$OUTPUT_DIR"/*.img "$OUTPUT_DIR/SHA256SUMS"
echo "To flash to an SD card (e.g. /dev/mmcblk0), run:"
echo "  $SCRIPT_DIR/flash-sd.sh $OUTPUT_DIR/kiddos-green-development-expandable.img /dev/mmcblk0"
echo "========================================================"
