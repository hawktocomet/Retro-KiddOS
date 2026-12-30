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

SDL_DIR="$WORKSPACE/build/deps/SDL2-2.30.3"
SYSROOT_DIR="$WORKSPACE/build/device-sysroot"
SDL_CFG_DIR="$WORKSPACE/build/arm64/sdl2-config/include-config-release/SDL2"
DEPS_CACHE="$INPUTS_DIR/deps-cache"

if [[ ! -f "$SYSROOT_DIR/usr/lib/libSDL2-2.0.so.0.3000.3" ]]; then
    echo "=== [0/3] Bootstrapping AArch64 device sysroot from stock image ==="
    mkdir -p "$WORKSPACE/build" "$SYSROOT_DIR"
    MTOOLS_SKIP_CHECK=1 mcopy -n -i "${STOCK_IMG}@@16777216" ::SYSTEM "$WORKSPACE/build/stock-SYSTEM.squashfs"
    unsquashfs -f -d "$SYSROOT_DIR" "$WORKSPACE/build/stock-SYSTEM.squashfs" usr/lib lib >/dev/null
    rm -f "$SYSROOT_DIR/usr/lib/libc.so" "$SYSROOT_DIR/usr/lib/libm.so"
    rm -f "$WORKSPACE/build/stock-SYSTEM.squashfs"
fi

if [[ ! -f "$SDL_CFG_DIR/SDL_config.h" ]]; then
    echo "=== [0/3] Bootstrapping SDL2 2.30.3 headers ==="
    mkdir -p "$WORKSPACE/build/deps" "$SDL_CFG_DIR" "$DEPS_CACHE"
    for spec in \
        "libsdl-org/SDL|release-2.30.3|SDL2-2.30.3.tar.gz" \
        "libsdl-org/SDL_image|release-2.8.2|SDL2_image-2.8.2.tar.gz" \
        "libsdl-org/SDL_ttf|release-2.22.0|SDL2_ttf-2.22.0.tar.gz"; do
        REPO="${spec%%|*}" ; REST="${spec#*|}" ; TAG="${REST%%|*}" ; ARCHIVE="${REST##*|}"
        [[ -f "$DEPS_CACHE/$ARCHIVE" ]] || gh release download "$TAG" -R "$REPO" -p "$ARCHIVE" -D "$DEPS_CACHE"
        tar -xzf "$DEPS_CACHE/$ARCHIVE" -C "$WORKSPACE/build/deps"
    done
    cp -f "$WORKSPACE/build/deps/SDL2_image-2.8.2/include/SDL_image.h" "$SDL_DIR/include/"
    cp -f "$WORKSPACE/build/deps/SDL2_ttf-2.22.0/SDL_ttf.h" "$SDL_DIR/include/"
    rm -rf "$WORKSPACE/build/arm64/sdl2-config" && cmake -S "$SDL_DIR" -B "$WORKSPACE/build/arm64/sdl2-config" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF >/dev/null
fi

echo "=== [1/3] Compiling ARM64 kiddos-ui and retropixel-server from current tree ==="
KIDDOS_BUILD_WORKSPACE="$WORKSPACE" bash "$ROOT/device/working-ui/build-kiddos-ui.sh"
mkdir -p "$WORKSPACE/build/arm64/hardware-service"
make -C "$ROOT/device/hardware-service" \
    BUILD_DIR="$WORKSPACE/build/arm64/hardware-service" \
    CXX=aarch64-linux-gnu-g++ all

# Test images opt in explicitly and carry the hook and marker on the card.
if [[ "${KIDDOS_TEST_GAME_OVERLAY:-0}" == 1 ]]; then
    echo "=== Compiling experimental themed game overlay ==="
    export KIDDOS_TEST_GAME_OVERLAY_LIBRARY="$WORKSPACE/build/arm64/libkiddos-system-overlay.so"
    CC=aarch64-linux-gnu-gcc bash "$ROOT/device/working-ui/graphics/build-system-overlay-hook.sh" "$KIDDOS_TEST_GAME_OVERLAY_LIBRARY"
    export KIDDOS_TEST_GAME_OVERLAY_SHA256="$(sha256sum "$KIDDOS_TEST_GAME_OVERLAY_LIBRARY" | awk '{print $1}')"
    # Never use an old accepted UI in an explicitly requested feature test.
    export KIDDOS_ACCEPTED_UI="$WORKSPACE/build/arm64/kiddos-ui"
else
    unset KIDDOS_TEST_GAME_OVERLAY_LIBRARY KIDDOS_TEST_GAME_OVERLAY_SHA256
fi

# The binary compiled above is the sole UI input for this image. Allowing a
# second accepted-UI path here can put one binary in SYSTEM and another in the
# update ZIP/runtime stage, where integrity repair then restores the mismatch.
UI_BIN="$WORKSPACE/build/arm64/kiddos-ui"
if [[ -n "${KIDDOS_ACCEPTED_UI:-}" && -f "$KIDDOS_ACCEPTED_UI" && \
      "$(sha256sum "$KIDDOS_ACCEPTED_UI" | awk '{print $1}')" != \
      "$(sha256sum "$UI_BIN" | awk '{print $1}')" ]]; then
    echo "KIDDOS_ACCEPTED_UI does not match the UI compiled in this build; refusing split runtime inputs." >&2
    exit 2
fi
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
echo "  $SCRIPT_DIR/flash-sd.sh $OUTPUT_DIR/kiddos-os.img /dev/mmcblk0"
echo "========================================================"
