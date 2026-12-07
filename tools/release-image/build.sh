#!/usr/bin/env bash
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
WORKSPACE="${KIDDOS_BUILD_WORKSPACE:-$ROOT/../Build-Workspace}"
STOCK_IMAGE="${KIDDOS_STOCK_IMAGE:-}"
AIRCRACK_MODULE="${KIDDOS_AIRCRACK_MODULE:-}"
RELEASE_LINUX_DTB="${KIDDOS_ACCEPTED_LINUX_DTB:-}"
ACCEPTED_UI="${KIDDOS_ACCEPTED_UI:-}"
ACCEPTED_HARDWARE="${KIDDOS_ACCEPTED_HARDWARE:-}"
OUTPUT_ARG="${1:?usage: $0 OUTPUT_DIRECTORY}"

readonly STOCK_SHA256="5239be9be3de5fe0cb41451de4ae478acb574f2e9e96420b3e956127e5504acd"
readonly AIRCRACK_SHA256="2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf"
readonly AIRCRACK_SRCVERSION="533BB7E5866E52F63B9ACCB"
readonly AIRCRACK_VERSION="v5.3.9_28540.20180627"
readonly STOCK_LINUX_DTB_SHA256="cd12a289f64051f2b9f4b6654404fad4513252eea500553b8d5bc771f7d9d5f4"
readonly ACCEPTED_LINUX_DTB_SHA256="72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782"
readonly ACCEPTED_UI_SHA256="4115713ab5a4c1615a522e76aee88b3f97da59bf6caea37fd99a40f664970cc1"
readonly ACCEPTED_HARDWARE_SHA256="b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24"
readonly TEST_CARD_BYTES=7948206080
readonly LINUX_DTB_NAME="rk3326-rppocket_v6_0-linux.dtb"
readonly KERNEL_RELEASE="4.4.189"
readonly SQUASHFS_VERSION="4.7.5"
readonly SYSTEM_OFFSET_BYTES=16777216
readonly P1_START_SECTORS=32768
readonly P1_SIZE_SECTORS=4194304
readonly P2_START_SECTORS=4227072
readonly P2_SIZE_SECTORS=65536
readonly SOURCE_DATE_EPOCH=1796256000

required_tools=(sha256sum sfdisk mcopy mdel mtype mdir mlabel unsquashfs mksquashfs \
    fsck.vfat e2fsck debugfs dd awk sed cmp python3 install readelf file modinfo \
    systemd-analyze rg flock findmnt gzip)
if [[ -n "$ACCEPTED_UI" || -n "$ACCEPTED_HARDWARE" ]]; then
    [[ -n "$RELEASE_LINUX_DTB" && -f "$ACCEPTED_UI" && -f "$ACCEPTED_HARDWARE" ]] || {
        echo 'provide the accepted DTB and both accepted binaries together' >&2
        exit 2
    }
else
    required_tools+=(aarch64-linux-gnu-g++ make)
fi
for tool in "${required_tools[@]}"; do
    command -v "$tool" >/dev/null || { echo "missing required tool: $tool" >&2; exit 2; }
done
[[ -n "$STOCK_IMAGE" && -f "$STOCK_IMAGE" && -r "$STOCK_IMAGE" ]] || { echo 'set KIDDOS_STOCK_IMAGE to the pinned V1.1.3 stock image' >&2; exit 2; }
[[ -n "$AIRCRACK_MODULE" && -f "$AIRCRACK_MODULE" && -r "$AIRCRACK_MODULE" ]] || { echo 'set KIDDOS_AIRCRACK_MODULE to the validated Aircrack module input' >&2; exit 2; }
[[ -x /usr/bin/time ]] || { echo 'missing required tool: /usr/bin/time' >&2; exit 2; }
if [[ -n "$RELEASE_LINUX_DTB" ]]; then
    [[ -f "$RELEASE_LINUX_DTB" && -r "$RELEASE_LINUX_DTB" ]] || {
        echo 'accepted Linux DTB is missing or unreadable' >&2
        exit 2
    }
    [[ "$(sha256sum -- "$RELEASE_LINUX_DTB" | awk '{print $1}')" == "$ACCEPTED_LINUX_DTB_SHA256" ]] || {
        echo 'accepted Linux DTB checksum mismatch' >&2
        exit 2
    }
    # Verify the factory seed asset and cheat data inputs against the baseline.
    packaged_assets=(device/working-ui/assets device/working-ui/cheat-data)
    git -C "$ROOT" diff --quiet d7dd7001cfb22c61d16e412bbd3bafd27647a933 -- device firmware || {
        echo 'handheld source or assets differ from the accepted baseline' >&2
        exit 2
    }
    [[ -z "$(git -C "$ROOT" ls-files --others -- "${packaged_assets[@]}")" ]] || {
        echo 'unexpected untracked factory seed assets' >&2
        exit 2
    }
fi
OUTPUT_BASE="$(basename -- "$OUTPUT_ARG")"
[[ "$OUTPUT_BASE" != . && "$OUTPUT_BASE" != / ]] || { echo 'invalid output directory' >&2; exit 2; }
mkdir -p "$(dirname -- "$OUTPUT_ARG")" "$WORKSPACE"
OUTPUT_PARENT="$(cd -- "$(dirname -- "$OUTPUT_ARG")" && pwd)"
OUT="$OUTPUT_PARENT/$OUTPUT_BASE"
[[ ! -e "$OUT" && ! -L "$OUT" ]] || { echo "refusing to reuse output directory: $OUT" >&2; exit 2; }
SCRATCH_ROOT="${KIDDOS_IMAGE_SCRATCH_ROOT:-$WORKSPACE/.kiddos-image-scratch}"
mkdir -p "$SCRATCH_ROOT"
GIT_COMMON="$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir)"
BUILD_LOCK="$GIT_COMMON/kiddos-release-image-builder.lock"
[[ ! -L "$BUILD_LOCK" ]] || { echo "refusing symlink build lock: $BUILD_LOCK" >&2; exit 2; }
exec 9>"$BUILD_LOCK"
flock -n 9 || { echo 'another KiddOS release-image build is active' >&2; exit 2; }
python3 "$SCRIPT_DIR/build-safety.py" recover --root "$SCRATCH_ROOT" --keep 3
RUN_ID="run-$(date -u +%Y%m%dT%H%M%SZ)-$$"
RUN_SCRATCH="$(python3 "$SCRIPT_DIR/build-safety.py" create --root "$SCRATCH_ROOT" --run-id "$RUN_ID")"
BUILD_SUCCESS=false
finish_build() {
    local status=$?
    trap - EXIT
    if [[ "$BUILD_SUCCESS" == true && $status -eq 0 ]]; then
        python3 "$SCRIPT_DIR/build-safety.py" finish --root "$SCRATCH_ROOT" \
            --path "$RUN_SCRATCH" --state success || status=$?
    else
        [[ -z "${OUT:-}" || ! -d "$OUT" ]] || \
            printf 'Build failed (status %s); output/log preserved at %s\n' "$status" "$OUT" >&2
        python3 "$SCRIPT_DIR/build-safety.py" finish --root "$SCRATCH_ROOT" \
            --path "$RUN_SCRATCH" --state failed --keep 3 || true
    fi
    exit "$status"
}
trap finish_build EXIT
trap 'status=$?; printf "Build command failed (status %s) at line %s\n" "$status" "$LINENO" >&2' ERR

BUILD="$RUN_SCRATCH/work"
ROOTFS="$BUILD/rootfs"
STAGE="$BUILD/stage"
P1_RAW="$BUILD/output-p1.fat"
TMPDIR="$RUN_SCRATCH/tmp"
mkdir -p "$BUILD" "$STAGE" "$TMPDIR"
export TMPDIR
python3 "$SCRIPT_DIR/build-safety.py" preflight \
    --path "$WORKSPACE" --path "$OUTPUT_PARENT" --path "$RUN_SCRATCH" \
    --minimum-free-gib 20 --minimum-memory-gib 6
mkdir "$OUT"
exec > >(tee "$OUT/build.log") 2>&1
printf 'Build workspace: %s\nScratch run: %s\nDisk-backed TMPDIR: %s\n' \
    "$WORKSPACE" "$RUN_SCRATCH" "$TMPDIR"
printf 'Build lock: %s (held until process exit)\n' "$GIT_COMMON/kiddos-release-image-builder.lock"

hash_file() { sha256sum "$1" | awk '{print $1}'; }
copy_stock_edit() {
    python3 - "$1" "$2" <<'PY'
import pathlib, sys
path = pathlib.Path(sys.argv[1])
data = path.read_text()
spec = sys.argv[2]
if spec == "autostart":
    replacements = [
        ("systemd-run /usr/bin/retropixel-server\n",
         "# KiddOS release owns the frontend and hardware-service lifecycle.\n", 1),
        ("systemctl stop volume; systemctl start volume &\n",
         "# KiddOS hardware service owns the volume rocker.\n", 1),
        ('amixer -c 0 cset numid=3 "178,178"\n',
         "# KiddOS hardware service applies the persisted startup audio policy.\n", 1),
        ('  /usr/bin/odroidgoa_utils.sh vol $(get_ee_setting "audio.volume")\n',
         "  : # KiddOS hardware service owns the shared audio mixer policy.\n", 1),
        (' /usr/bin/odroidgoa_utils.sh vol $(get_ee_setting "audio.volume")\n',
         " # KiddOS hardware service owns the shared audio mixer policy.\n", 1),
    ]
elif spec == "startservices":
    marker = "# handle WEBUI\n"
    if data.count(marker) != 1:
        raise SystemExit("stock startservices WebUI block did not match expected V1.1.3 source")
    data = data.split(marker, 1)[0] + "# KiddOS release does not install or start the stock WebUI.\n"
    path.write_text(data)
    sys.exit(0)
elif spec == "retroarch":
    replacements = [
        ('input_audio_mute = "f9"\n', 'input_audio_mute = "nul"\n', 1),
        ('input_volume_down = "subtract"\n', 'input_volume_down = "nul"\n', 1),
        ('input_volume_up = "add"\n', 'input_volume_up = "nul"\n', 1),
        ('network_cmd_enable = "true"\n', 'network_cmd_enable = "false"\n', 1),
        ('joypad_autoconfig_dir = "/tmp/joypads"\n',
         'joypad_autoconfig_dir = "/storage/joypads"\n', 1),
    ]
elif spec == "joypad":
    replacements = [
        ('input_r2_btn = "7"\n', 'input_r2_btn = "nul"\n', 1),
        ('input_toggle_fast_forward_btn = "7"',
         'input_toggle_fast_forward_btn = "nul"', 1),
    ]
elif spec == "early-launcher":
    replacements = [
        ('LOG=/storage/.config/kiddos-boot.log\nexec >>"$LOG" 2>&1\n',
         'DIAGNOSTICS=/usr/libexec/kiddos-boot-diagnostics\n'
         'LOG=/storage/.config/kiddos-boot.log\n'
         '"$DIAGNOSTICS" prepare-early-log "$LOG" >/dev/null 2>&1 || true\n'
         'exec >>"$LOG" 2>&1\n'
         'finish_log() { "$DIAGNOSTICS" prepare-early-log "$LOG" >/dev/null 2>&1 || true; }\n'
         'trap finish_log EXIT\n', 1),
        ('    --setenv=HOME=/storage "$KIDDOS"; then\n',
         '    --setenv=HOME=/storage /usr/libexec/kiddos-boot-diagnostics run kiddos-ui -- "$KIDDOS"; then\n', 1),
    ]
else:
    raise SystemExit("unknown stock edit")

for old, new, expected in replacements:
    actual = data.count(old)
    if actual != expected:
        raise SystemExit(f"{path}: expected {expected} instances of {old.strip()!r}, found {actual}")
    data = data.replace(old, new)
path.write_text(data)
PY
}

printf 'Pinned stock: %s\n' "$STOCK_IMAGE"
actual_stock=$(hash_file "$STOCK_IMAGE")
[[ "$actual_stock" == "$STOCK_SHA256" ]] || { echo "stock image checksum mismatch: $actual_stock" >&2; exit 3; }
printf 'Stock SHA-256: %s\n' "$actual_stock"
[[ "$(mksquashfs -version 2>&1 | sed -n '1p')" == *"$SQUASHFS_VERSION"* ]] || { echo "mksquashfs must be $SQUASHFS_VERSION" >&2; exit 3; }
[[ "$(unsquashfs -version 2>&1 | sed -n '1p')" == *"$SQUASHFS_VERSION"* ]] || { echo "unsquashfs must be $SQUASHFS_VERSION" >&2; exit 3; }

aircrack_sha=$(hash_file "$AIRCRACK_MODULE")
[[ "$aircrack_sha" == "$AIRCRACK_SHA256" ]] || { echo "Aircrack module checksum mismatch: $aircrack_sha" >&2; exit 3; }
[[ "$(modinfo -F vermagic "$AIRCRACK_MODULE")" == "$KERNEL_RELEASE SMP mod_unload aarch64" ]] || { echo "Aircrack module vermagic mismatch" >&2; exit 3; }
[[ "$(modinfo -F version "$AIRCRACK_MODULE")" == "$AIRCRACK_VERSION" ]] || { echo "Aircrack module version mismatch" >&2; exit 3; }
[[ "$(modinfo -F srcversion "$AIRCRACK_MODULE")" == "$AIRCRACK_SRCVERSION" ]] || { echo "Aircrack module srcversion mismatch" >&2; exit 3; }

echo '===== PREPARING ARM64 PAYLOAD ====='
if [[ -n "$ACCEPTED_UI" ]]; then
    UI_BINARY="$BUILD/kiddos-ui.accepted"
    HARDWARE_BINARY="$BUILD/retropixel-server.accepted"
    install -m 0755 "$ACCEPTED_UI" "$UI_BINARY"
    install -m 0755 "$ACCEPTED_HARDWARE" "$HARDWARE_BINARY"
    payload_origin=accepted-binaries
else
    KIDDOS_BUILD_WORKSPACE="$WORKSPACE" bash "$ROOT/device/working-ui/build-kiddos-ui.sh"
    mkdir -p "$WORKSPACE/build/arm64"
    make -C "$ROOT/device/hardware-service" \
        BUILD_DIR="$WORKSPACE/build/arm64/hardware-service" \
        CXX=aarch64-linux-gnu-g++ all
    UI_BINARY="$WORKSPACE/build/arm64/kiddos-ui"
    HARDWARE_BINARY="$WORKSPACE/build/arm64/hardware-service/retropixel-server"
    payload_origin=rebuilt
fi
if [[ -n "$RELEASE_LINUX_DTB" ]]; then
    [[ "$(hash_file "$UI_BINARY")" == "$ACCEPTED_UI_SHA256" ]] || { echo 'accepted UI checksum mismatch' >&2; exit 4; }
    [[ "$(hash_file "$HARDWARE_BINARY")" == "$ACCEPTED_HARDWARE_SHA256" ]] || { echo 'accepted hardware service checksum mismatch' >&2; exit 4; }
fi
[[ "$(readelf -h "$UI_BINARY" | awk -F: '/Machine:/{gsub(/^[ \t]+/,"",$2); print $2}')" == AArch64 ]] || { echo 'frontend is not AArch64' >&2; exit 4; }
[[ "$(readelf -h "$HARDWARE_BINARY" | awk -F: '/Machine:/{gsub(/^[ \t]+/,"",$2); print $2}')" == AArch64 ]] || { echo 'hardware service is not AArch64' >&2; exit 4; }

IMAGE="$OUT/kiddos-christmas-2026.img"
cp --sparse=always --reflink=auto -- "$STOCK_IMAGE" "$IMAGE"
python3 "$SCRIPT_DIR/factory-audit.py" compact "$IMAGE" "$TEST_CARD_BYTES"
STOCK_SYSTEM="$BUILD/SYSTEM.stock.squashfs"
MTOOLS_SKIP_CHECK=1 mcopy -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::SYSTEM "$STOCK_SYSTEM"
/usr/bin/time -f 'unsquashfs stock: elapsed=%E max_rss_kb=%M exit=%x' \
    -o "$OUT/unsquashfs-stock.time" \
    unsquashfs -mem 1G -processors 2 -no-progress -d "$ROOTFS" "$STOCK_SYSTEM"
cat "$OUT/unsquashfs-stock.time"
rm -f -- "$STOCK_SYSTEM"

[[ -f "$ROOTFS/usr/cache/shadow" ]] || { echo 'expected stock protected shadow file missing' >&2; exit 4; }
chmod u+r "$ROOTFS/usr/cache/shadow"
if [[ -n "$RELEASE_LINUX_DTB" ]]; then
    python3 "$SCRIPT_DIR/factory-audit.py" patch-resize "$ROOTFS/usr/lib/libreelec/fs-resize"
    sh -n "$ROOTFS/usr/lib/libreelec/fs-resize"
fi

echo '===== PREPARING KIDDOS PAYLOAD ====='
PAYLOAD="$STAGE/usr/share/kiddos-release/payload"
WIRELESS="$STAGE/usr/share/kiddos-release/wireless"
mkdir -p "$PAYLOAD/storage/roms/.kiddos" \
    "$PAYLOAD/storage/roms/.kiddos/cheat-data" \
    "$PAYLOAD/storage/roms/.kiddos-ui-assets" \
    "$PAYLOAD/storage/cores" \
    "$PAYLOAD/storage/joypads" \
    "$PAYLOAD/storage/.config/kiddos/retroarch" \
    "$PAYLOAD/storage/.config/kiddos/retroarch/remaps/Gambatte" \
    "$PAYLOAD/storage/.config/retroarch" \
    "$PAYLOAD/rpp-wireless-persist/overlays/aircrack/lib/modules/$KERNEL_RELEASE/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu" \
    "$WIRELESS" "$STAGE/usr/share/kiddos-release/systemd" \
    "$STAGE/usr/bin" "$STAGE/usr/libexec" \
    "$STAGE/usr/lib/systemd/system/kernel-overlays.service.d"

install -m 0755 "$UI_BINARY" "$PAYLOAD/storage/roms/.kiddos/kiddos-ui"
install -m 0755 "$HARDWARE_BINARY" "$PAYLOAD/storage/roms/.kiddos/retropixel-server"
install -m 0755 "$ROOT/device/working-ui/wifi_helper.py" \
    "$PAYLOAD/storage/roms/.kiddos/wifi_helper.py"
install -m 0644 "$ROOT/device/working-ui/mpv-input.conf" \
    "$PAYLOAD/storage/.config/kiddos/mpv-input.conf"
install -m 0644 "$ROOT/device/working-ui/alsa-output.conf" \
    "$PAYLOAD/storage/.config/kiddos/alsa-output.conf"
printf 'wifi-enabled=0\n' > "$PAYLOAD/storage/.config/kiddos/wifi-enabled.conf"
chmod 0600 "$PAYLOAD/storage/.config/kiddos/wifi-enabled.conf"
cat > "$PAYLOAD/storage/.config/kiddos/slots.conf" <<'EOF'
KIDDOS_SLOTS_V1
""
""
""
""
""
""
""
""
""
""
""
""
""
""
""
""
EOF
cat > "$PAYLOAD/storage/.config/kiddos/experience.conf" <<'EOF'
KIDDOS_EXPERIENCE_V5
D 0
D 0
D 0
D 0
0
EOF
chmod 0600 "$PAYLOAD/storage/.config/kiddos/slots.conf" \
    "$PAYLOAD/storage/.config/kiddos/experience.conf"
FONT_SOURCE="$ROOTFS/usr/config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf"
FONT_TARGET="$PAYLOAD/storage/.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf"
[[ -f "$FONT_SOURCE" && "$(stat -c '%s' "$FONT_SOURCE")" == 240312 ]] || {
    echo 'stock Cabin-Bold.ttf is missing or has an unexpected size' >&2
    exit 5
}
mkdir -p "$(dirname "$FONT_TARGET")"
install -m 0644 "$FONT_SOURCE" "$FONT_TARGET"
install -m 0644 "$ROOT/device/working-ui/retroarch-profiles/gb.cfg" \
    "$PAYLOAD/storage/.config/kiddos/retroarch/gb.cfg"
install -m 0644 "$ROOT/device/working-ui/retroarch-profiles/gbc.cfg" \
    "$PAYLOAD/storage/.config/kiddos/retroarch/gbc.cfg"
install -m 0644 "$ROOT/device/working-ui/retroarch-profiles/handheld-lcd.glslp" \
    "$PAYLOAD/storage/.config/kiddos/retroarch/handheld-lcd.glslp"
install -m 0644 "$ROOT/device/working-ui/retroarch-profiles/GO-Super Gamepad.cfg" \
    "$PAYLOAD/storage/joypads/GO-Super Gamepad.cfg"
install -m 0644 "$ROOT/device/working-ui/retroarch-profiles/Gambatte.rmp" \
    "$PAYLOAD/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp"
ASSETS="$ROOT/device/working-ui/assets"
FLAT_ASSETS="$PAYLOAD/storage/roms/.kiddos-ui-assets"
install -m 0644 "$ASSETS/cc0-icons/"{games,movies,music,tv-shows}.png "$FLAT_ASSETS/"
install -m 0644 "$ASSETS/branding/retro-kiddos-emblem.png" "$FLAT_ASSETS/"
install -m 0644 "$ASSETS/tabler-icons/"{settings.png,lock.png,arrows-move.png,circle-letter-a.png,LICENSE} \
    "$FLAT_ASSETS/"
install -m 0644 "$ASSETS/lucide-icons/LICENSE" "$FLAT_ASSETS/lucide-icons-LICENSE.txt"
cp -a "$ROOT/device/working-ui/cheat-data/." \
    "$PAYLOAD/storage/roms/.kiddos/cheat-data/"
install -m 0755 "$ROOT/firmware/boot/kiddos-early-start.sh" \
    "$PAYLOAD/storage/.config/kiddos-early-start.sh"
copy_stock_edit "$PAYLOAD/storage/.config/kiddos-early-start.sh" early-launcher
sh -n "$PAYLOAD/storage/.config/kiddos-early-start.sh"
cat > "$PAYLOAD/storage/.config/kiddos/audio.conf" <<'EOF'
version=1
volume=25
maximum=40
muted=false
EOF
chmod 0600 "$PAYLOAD/storage/.config/kiddos/audio.conf"

install -m 0644 "$AIRCRACK_MODULE" \
    "$PAYLOAD/rpp-wireless-persist/overlays/aircrack/lib/modules/$KERNEL_RELEASE/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
printf '%s\n' "$AIRCRACK_SHA256" > "$PAYLOAD/rpp-wireless-persist/aircrack.sha256"
printf 'aircrack\n' > "$PAYLOAD/rpp-wireless-persist/desired"
chmod 0600 "$PAYLOAD/rpp-wireless-persist/aircrack.sha256" "$PAYLOAD/rpp-wireless-persist/desired"
cat > "$PAYLOAD/rpp-wireless-persist/PROVENANCE.txt" <<EOF
driver=Aircrack-ng 5.3.9
module_version=$AIRCRACK_VERSION
kernel_release=$KERNEL_RELEASE
vermagic=$(modinfo -F vermagic "$AIRCRACK_MODULE")
srcversion=$AIRCRACK_SRCVERSION
sha256=$AIRCRACK_SHA256
license=$(modinfo -F license "$AIRCRACK_MODULE")
source_report=RetroPixel-Kernel-Investigation-final-report
validation_report=RetroPixel-Driver-Testing-aircrack-overlay-deployment-and-rollback
EOF
chmod 0644 "$PAYLOAD/rpp-wireless-persist/PROVENANCE.txt"

for script in boot-guard.sh consume-overlay.sh health-check.sh clean-shutdown.sh device-control.sh; do
    install -m 0755 "$SCRIPT_DIR/wireless/$script" "$WIRELESS/$script"
done
for unit in rpp-wireless-select.service rpp-wireless-consume.service \
    rpp-wireless-health.service rpp-wireless-health.timer \
    rpp-wireless-clean-shutdown.service 10-rpp-wireless-guard.conf; do
    install -m 0644 "$SCRIPT_DIR/systemd/$unit" "$STAGE/usr/share/kiddos-release/systemd/$unit"
done
install -m 0755 "$SCRIPT_DIR/system/kiddos-storage-seed.py" "$STAGE/usr/libexec/kiddos-storage-seed.py"
install -m 0755 "$SCRIPT_DIR/system/kiddos-boot-diagnostics.py" "$STAGE/usr/libexec/kiddos-boot-diagnostics"
install -m 0755 "$SCRIPT_DIR/system/kiddos-firstboot-identity.sh" "$STAGE/usr/libexec/kiddos-firstboot-identity"
install -m 0755 "$SCRIPT_DIR/system/seed-gamepad-profile.sh" "$STAGE/usr/libexec/kiddos-seed-gamepad-profile"
install -m 0755 "$SCRIPT_DIR/system/kiddos-wifi-policy.sh" "$STAGE/usr/libexec/kiddos-wifi-policy"
install -m 0755 "$SCRIPT_DIR/system/userconfig-setup.sh" "$STAGE/usr/bin/userconfig-setup"
install -m 0644 "$SCRIPT_DIR/system/kiddos-storage-seed.service" "$STAGE/usr/lib/systemd/system/kiddos-storage-seed.service"
install -m 0644 "$SCRIPT_DIR/system/kiddos-hardware.service" "$STAGE/usr/lib/systemd/system/kiddos-hardware.service"
install -m 0644 "$SCRIPT_DIR/system/kiddos-early.service" "$STAGE/usr/lib/systemd/system/kiddos-early.service"
install -m 0644 "$SCRIPT_DIR/system/kiddos-firstboot-identity.service" "$STAGE/usr/lib/systemd/system/kiddos-firstboot-identity.service"
install -m 0644 "$SCRIPT_DIR/system/kiddos-wifi-policy.service" "$STAGE/usr/lib/systemd/system/kiddos-wifi-policy.service"
install -m 0644 "$SCRIPT_DIR/system/kiddos-boot-diagnostics.service" "$STAGE/usr/lib/systemd/system/kiddos-boot-diagnostics.service"
install -m 0644 "$SCRIPT_DIR/system/kiddos-boot-diagnostics-snapshot.service" "$STAGE/usr/lib/systemd/system/kiddos-boot-diagnostics-snapshot.service"
install -m 0644 "$SCRIPT_DIR/system/kiddos-boot-diagnostics.timer" "$STAGE/usr/lib/systemd/system/kiddos-boot-diagnostics.timer"
install -D -m 0644 "$SCRIPT_DIR/system/fs-resize-firstboot.conf" \
    "$STAGE/usr/lib/systemd/system/fs-resize.service.d/10-kiddos-firstboot-completion.conf"
install -D -m 0644 "$SCRIPT_DIR/system/userconfig-diagnostics.conf" \
    "$STAGE/usr/lib/systemd/system/userconfig.service.d/10-kiddos-firstboot-diagnostics.conf"
for unit in rpp-wireless-select.service rpp-wireless-consume.service \
    rpp-wireless-health.service rpp-wireless-health.timer \
    rpp-wireless-clean-shutdown.service; do
    install -m 0644 "$STAGE/usr/share/kiddos-release/systemd/$unit" \
        "$STAGE/usr/lib/systemd/system/$unit"
done
install -m 0644 "$STAGE/usr/share/kiddos-release/systemd/10-rpp-wireless-guard.conf" \
    "$STAGE/usr/lib/systemd/system/kernel-overlays.service.d/10-rpp-wireless-guard.conf"

mkdir -p "$ROOTFS/usr/share/kiddos-release" "$ROOTFS/usr/libexec" \
    "$ROOTFS/usr/lib/systemd/system/multi-user.target.wants" \
    "$ROOTFS/usr/lib/systemd/system/sysinit.target.wants" \
    "$ROOTFS/usr/lib/systemd/system/timers.target.wants" \
    "$ROOTFS/usr/lib/systemd/system/kernel-overlays.service.requires" \
    "$ROOTFS/usr/lib/systemd/system/kernel-overlays.service.d" \
    "$ROOTFS/etc/systemd/system"
cp -a "$STAGE/usr/share/kiddos-release/." "$ROOTFS/usr/share/kiddos-release/"
cp -a "$STAGE/usr/libexec/." "$ROOTFS/usr/libexec/"
cp -a "$STAGE/usr/lib/systemd/system/." "$ROOTFS/usr/lib/systemd/system/"
cp -a "$STAGE/usr/bin/userconfig-setup" "$ROOTFS/usr/bin/userconfig-setup"

for unit in kiddos-storage-seed.service kiddos-hardware.service kiddos-early.service \
    kiddos-firstboot-identity.service kiddos-wifi-policy.service rpp-wireless-health.timer \
    rpp-wireless-clean-shutdown.service; do
    ln -sfn "../$unit" "$ROOTFS/usr/lib/systemd/system/multi-user.target.wants/$unit"
done
ln -sfn ../kiddos-boot-diagnostics.service \
    "$ROOTFS/usr/lib/systemd/system/sysinit.target.wants/kiddos-boot-diagnostics.service"
ln -sfn ../kiddos-boot-diagnostics.timer \
    "$ROOTFS/usr/lib/systemd/system/sysinit.target.wants/kiddos-boot-diagnostics.timer"
ln -sfn ../rpp-wireless-consume.service \
    "$ROOTFS/usr/lib/systemd/system/sysinit.target.wants/rpp-wireless-consume.service"
ln -sfn ../rpp-wireless-select.service \
    "$ROOTFS/usr/lib/systemd/system/kernel-overlays.service.requires/rpp-wireless-select.service"

# These stock services compete with KiddOS controls or launch the excluded UI.
rm -f "$ROOTFS/usr/lib/systemd/system/multi-user.target.wants/volume.service"
ln -sfn /dev/null "$ROOTFS/etc/systemd/system/volume.service"
rm -f "$ROOTFS/usr/lib/systemd/system/webui.service" \
    "$ROOTFS/usr/lib/systemd/system/multi-user.target.wants/webui.service"
rm -rf "$ROOTFS/usr/share/webui"

# Copy-only modifications to the extracted stock SYSTEM filesystem.
copy_stock_edit "$ROOTFS/usr/bin/autostart.sh" autostart
copy_stock_edit "$ROOTFS/usr/bin/startservices.sh" startservices
bash -n "$ROOTFS/usr/bin/autostart.sh"
bash -n "$ROOTFS/usr/bin/startservices.sh"
copy_stock_edit "$ROOTFS/usr/config/retroarch/retroarch.cfg" retroarch
copy_stock_edit \
    "$ROOTFS/etc/retroarch-joypad-autoconfig/GO-Super Gamepad_SDL.cfg" joypad
install -m 0644 \
    "$ROOTFS/etc/retroarch-joypad-autoconfig/GO-Super Gamepad_SDL.cfg" \
    "$PAYLOAD/storage/joypads/GO-Super Gamepad_SDL.cfg"
copy_stock_edit \
    "$ROOTFS/etc/retroarch-joypad-autoconfig/GO-Super Gamepad.cfg" joypad
install -m 0644 \
    "$ROOTFS/etc/retroarch-joypad-autoconfig/GO-Super Gamepad.cfg" \
    "$PAYLOAD/storage/joypads/GO-Super Gamepad.cfg"
for audio_key in input_audio_mute input_volume_down input_volume_up; do
    rg -q "^${audio_key} = \"nul\"$" \
        "$ROOTFS/usr/config/retroarch/retroarch.cfg" || {
        echo "RetroArch audio control $audio_key was not disabled" >&2
        exit 5
    }
done
for gamepad_profile in \
    "$PAYLOAD/storage/joypads/GO-Super Gamepad.cfg" \
    "$PAYLOAD/storage/joypads/GO-Super Gamepad_SDL.cfg"; do
    for input_key in input_r2_btn input_toggle_fast_forward_btn; do
        rg -Fq "$input_key = \"nul\"" "$gamepad_profile" || {
            echo "RetroArch volume-rocker binding $input_key was not disabled in $gamepad_profile" >&2
            exit 5
        }
    done
done
rg -Fq 'input_remapping_directory = "/storage/.config/kiddos/retroarch/remaps"' \
    "$PAYLOAD/storage/.config/kiddos/retroarch/gb.cfg"
rg -Fq 'input_remapping_directory = "/storage/.config/kiddos/retroarch/remaps"' \
    "$PAYLOAD/storage/.config/kiddos/retroarch/gbc.cfg"
rg -Fq 'input_player1_btn_x = "14"' \
    "$PAYLOAD/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp"
rg -Fq 'input_player1_btn_y = "15"' \
    "$PAYLOAD/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp"
rg -Fq 'pcm.!default {' "$PAYLOAD/storage/.config/kiddos/alsa-output.conf"
rg -Fq 'slave.pcm "kiddos_guard"' \
    "$PAYLOAD/storage/.config/kiddos/alsa-output.conf"
rg -q '^pcm\.kiddos_guard \{' \
    "$PAYLOAD/storage/.config/kiddos/alsa-output.conf"
rg -q 'resolution 2' \
    "$PAYLOAD/storage/.config/kiddos/alsa-output.conf"
rg -q 'name "KiddOS Output Guard"' \
    "$PAYLOAD/storage/.config/kiddos/alsa-output.conf"

[[ -f "$ROOTFS/usr/lib/libretro/gambatte_libretro.so" ]] || { echo 'stock Gambatte core missing' >&2; exit 5; }
install -m 0644 "$ROOTFS/usr/lib/libretro/gambatte_libretro.so" \
    "$PAYLOAD/storage/cores/gambatte_libretro.so"

python3 "$SCRIPT_DIR/system/kiddos-storage-seed.py" inventory \
    --payload "$PAYLOAD" --wireless "$WIRELESS"

cp -a "$STAGE/." "$ROOTFS/"
for script in "$ROOTFS/usr/libexec/kiddos-firstboot-identity" \
    "$ROOTFS/usr/libexec/kiddos-wifi-policy" \
    "$ROOTFS/usr/libexec/kiddos-seed-gamepad-profile" \
    "$ROOTFS/usr/share/kiddos-release/wireless/"*.sh; do
    sh -n "$script"
done
sh -n "$ROOTFS/usr/bin/userconfig-setup"
sh -n "$ROOT/firmware/boot/kiddos-early-start.sh"

# Use the real seeded executables during static unit verification. Remove the
# temporary copies before packing SYSTEM, leaving first boot to seed STORAGE.
python3 "$SCRIPT_DIR/tests/factory-provisioning-test.py" "$ROOTFS" "$BUILD/verify-seed" \
    | tee "$OUT/initialized-runtime-validation.txt"
python3 "$SCRIPT_DIR/tests/factory-boot-diagnostics-test.py" "$ROOTFS" "$BUILD/verify-diagnostics" \
    | tee "$OUT/diagnostics-validation.txt"
mkdir -p "$ROOTFS/storage/roms/.kiddos" "$ROOTFS/storage/.config"
install -m 0755 "$BUILD/verify-seed/storage/roms/.kiddos/retropixel-server" "$ROOTFS/storage/roms/.kiddos/"
install -m 0755 "$BUILD/verify-seed/storage/.config/kiddos-early-start.sh" "$ROOTFS/storage/.config/"

# Validate local unit syntax against this modified SYSTEM without starting units.
systemd-analyze verify --root="$ROOTFS" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-storage-seed.service" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-hardware.service" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-early.service" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-firstboot-identity.service" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-wifi-policy.service" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-boot-diagnostics.service" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-boot-diagnostics-snapshot.service" \
    "$ROOTFS/usr/lib/systemd/system/kiddos-boot-diagnostics.timer" \
    "$ROOTFS/usr/lib/systemd/system/userconfig.service" \
    "$ROOTFS/usr/lib/systemd/system/fs-resize.service" \
    "$ROOTFS/usr/lib/systemd/system/fs-resize.target" \
    "$ROOTFS/usr/lib/systemd/system/rpp-wireless-select.service" \
    "$ROOTFS/usr/lib/systemd/system/rpp-wireless-consume.service" \
    "$ROOTFS/usr/lib/systemd/system/rpp-wireless-health.service" \
    "$ROOTFS/usr/lib/systemd/system/rpp-wireless-health.timer" \
    "$ROOTFS/usr/lib/systemd/system/rpp-wireless-clean-shutdown.service"
rm -f "$ROOTFS/storage/roms/.kiddos/retropixel-server" \
    "$ROOTFS/storage/.config/kiddos-early-start.sh"
rmdir "$ROOTFS/storage/roms/.kiddos" "$ROOTFS/storage/roms" \
    "$ROOTFS/storage/.config" 2>/dev/null || true

CONNMAN_STATE="$ROOTFS/var/lib/connman"
if [[ -d "$CONNMAN_STATE" ]]; then
    while IFS= read -r -d '' profile; do
        rm -rf -- "$profile"
    done < <(find "$CONNMAN_STATE" -mindepth 1 -maxdepth 1 -name 'wifi_*' -print0)
fi

if rg -n -i 'systemctl start webui|systemd-run.*/usr/bin/retropixel-server|rpp-multiplayer' \
    "$ROOTFS/usr/bin/autostart.sh" "$ROOTFS/usr/bin/startservices.sh" \
    "$ROOTFS/usr/share/kiddos-release/wireless"; then
    echo 'excluded service or multiplayer reference remains in active startup artifacts' >&2
    exit 6
fi
if [[ -d "$CONNMAN_STATE" ]] && \
   find "$CONNMAN_STATE" -mindepth 1 -maxdepth 1 -name 'wifi_*' -print -quit | grep -q .; then
    echo 'stock Wi-Fi profile remains in the generated image' >&2
    exit 6
fi
[[ ! -e "$ROOTFS/usr/lib/systemd/system/webui.service" && \
   ! -e "$ROOTFS/usr/lib/systemd/system/multi-user.target.wants/webui.service" && \
   ! -e "$ROOTFS/usr/share/webui" ]] || { echo 'stock WebUI remains in image' >&2; exit 6; }
[[ -L "$ROOTFS/etc/systemd/system/volume.service" ]] || { echo 'stock volume service is not masked' >&2; exit 6; }

# The SYSTEM image is SquashFS; normalize protected stock metadata while using
# fixed timestamps. The original stock image is never opened for writing.
chmod u+r "$ROOTFS/usr/cache/shadow"
NEW_SYSTEM="$BUILD/SYSTEM.kiddos.squashfs"
/usr/bin/time -f 'mksquashfs KiddOS SYSTEM: elapsed=%E max_rss_kb=%M exit=%x' \
    -o "$OUT/mksquashfs.time" \
    mksquashfs "$ROOTFS" "$NEW_SYSTEM" \
    -comp lzo -b 524288 -all-root -noappend -no-progress -processors 2 -mem 2G \
    -mkfs-time "$SOURCE_DATE_EPOCH" -all-time "$SOURCE_DATE_EPOCH" -exit-on-error \
    -p 'usr/lib/dbus/dbus-daemon-launch-helper m 4750 0 81' \
    -p 'usr/cache/shadow m 0000 0 0' -pseudo-override
cat "$OUT/mksquashfs.time"
touch -d "@$SOURCE_DATE_EPOCH" "$NEW_SYSTEM"

# Replace only the SYSTEM and MD5 files inside the disposable image's FAT32 p1.
MTOOLS_SKIP_CHECK=1 mdel -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::SYSTEM
MTOOLS_SKIP_CHECK=1 mcopy -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" "$NEW_SYSTEM" ::SYSTEM
system_md5=$(md5sum "$NEW_SYSTEM" | awk '{print $1}')
printf '%s  target/SYSTEM\n' "$system_md5" > "$BUILD/SYSTEM.MD5"
touch -d "@$SOURCE_DATE_EPOCH" "$BUILD/SYSTEM.MD5"
MTOOLS_SKIP_CHECK=1 mcopy -o -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" "$BUILD/SYSTEM.MD5" ::SYSTEM.md5
rm -f -- "$NEW_SYSTEM"

expected_dtb_sha="$STOCK_LINUX_DTB_SHA256"
if [[ -n "$RELEASE_LINUX_DTB" ]]; then
    # Apply the exact owner-accepted artifact only to the disposable image.
    install -m 0644 "$RELEASE_LINUX_DTB" "$BUILD/$LINUX_DTB_NAME"
    [[ "$(hash_file "$BUILD/$LINUX_DTB_NAME")" == "$ACCEPTED_LINUX_DTB_SHA256" ]]
    touch -d "@$SOURCE_DATE_EPOCH" "$BUILD/$LINUX_DTB_NAME"
    MTOOLS_SKIP_CHECK=1 mcopy -o -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" "$BUILD/$LINUX_DTB_NAME" "::$LINUX_DTB_NAME"
    expected_dtb_sha="$ACCEPTED_LINUX_DTB_SHA256"
fi

# Normalize the stock FAT volume label and deterministic root-entry timestamps
# directly inside the disposable output image's first partition.
P2_RAW="$BUILD/output-p2.ext4"
MTOOLS_SKIP_CHECK=1 mlabel -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::RETROPIXEL
python3 "$SCRIPT_DIR/normalize-fat-timestamps.py" \
    "$IMAGE" "$SOURCE_DATE_EPOCH" "$SYSTEM_OFFSET_BYTES" \
    "$((P1_SIZE_SECTORS * 512))"
dd if="$IMAGE" of="$P1_RAW" bs=4M iflag=skip_bytes,count_bytes \
    skip="$((P1_START_SECTORS * 512))" count="$((P1_SIZE_SECTORS * 512))" status=none
dd if="$IMAGE" of="$P2_RAW" bs=4M iflag=skip_bytes,count_bytes \
    skip="$((P2_START_SECTORS * 512))" count="$((P2_SIZE_SECTORS * 512))" status=none

sfdisk --dump "$STOCK_IMAGE" | awk '/ : start=/{sub(/^[^:]+/,"PART"); print}' > "$BUILD/stock-partitions.normalized"
sfdisk --dump "$IMAGE" | awk '/ : start=/{sub(/^[^:]+/,"PART"); print}' > "$BUILD/output-partitions.normalized"
cmp "$BUILD/stock-partitions.normalized" "$BUILD/output-partitions.normalized"
{
    sfdisk --dump "$IMAGE"
    fsck.vfat -n "$P1_RAW"
    e2fsck -fn "$P2_RAW"
} > "$OUT/filesystem-validation.txt" 2>&1
cat "$OUT/filesystem-validation.txt"
{
    python3 "$SCRIPT_DIR/factory-audit.py" boot-prefix "$IMAGE" "$STOCK_IMAGE"
    python3 "$SCRIPT_DIR/factory-audit.py" storage "$P2_RAW"
    echo 'FAT boot file inventory:'
    MTOOLS_SKIP_CHECK=1 mdir -a -b -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::/
    MTOOLS_SKIP_CHECK=1 mdir -a -b -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::/extlinux/
} > "$OUT/image-content-audit.txt"
cat "$OUT/image-content-audit.txt"
for directory in ::/ ::/extlinux/; do
    MTOOLS_SKIP_CHECK=1 mdir -a -b -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" "$directory" | LC_ALL=C sort -f | LC_ALL=C tr '[:lower:]' '[:upper:]' > "$BUILD/final-fat.list"
    MTOOLS_SKIP_CHECK=1 mdir -a -b -i "${STOCK_IMAGE}@@${SYSTEM_OFFSET_BYTES}" "$directory" | LC_ALL=C sort -f | LC_ALL=C tr '[:lower:]' '[:upper:]' > "$BUILD/stock-fat.list"
    cmp "$BUILD/final-fat.list" "$BUILD/stock-fat.list"
done

# Reopen and validate the final image SYSTEM, injected payload, protected metadata,
# core driver provenance and absence of WebUI. Extract only KiddOS's payload for
# verification so the builder does not need a second full expanded SYSTEM tree.
MTOOLS_SKIP_CHECK=1 mcopy -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::SYSTEM "$BUILD/SYSTEM.final.squashfs"
unsquashfs -s "$BUILD/SYSTEM.final.squashfs"
/usr/bin/time -f 'unsquashfs payload verification: elapsed=%E max_rss_kb=%M exit=%x' \
    -o "$OUT/unsquashfs-final.time" \
    unsquashfs -mem 1G -processors 2 -no-progress \
    -d "$BUILD/final-root" "$BUILD/SYSTEM.final.squashfs" \
    usr/share/kiddos-release/payload usr/share/kiddos-release/wireless \
    usr/libexec/kiddos-storage-seed.py usr/libexec/kiddos-seed-gamepad-profile \
    usr/libexec/kiddos-boot-diagnostics \
    usr/bin/userconfig-setup \
    usr/bin/autostart.sh usr/bin/startservices.sh \
    usr/lib/systemd/system/kiddos-storage-seed.service \
    usr/lib/systemd/system/kiddos-hardware.service \
    usr/lib/systemd/system/kiddos-early.service \
    usr/lib/systemd/system/kiddos-firstboot-identity.service \
    usr/lib/systemd/system/kiddos-wifi-policy.service \
    usr/lib/systemd/system/kiddos-boot-diagnostics.service \
    usr/lib/systemd/system/kiddos-boot-diagnostics-snapshot.service \
    usr/lib/systemd/system/kiddos-boot-diagnostics.timer \
    usr/lib/systemd/system/fs-resize.service.d/10-kiddos-firstboot-completion.conf \
    usr/lib/systemd/system/userconfig.service \
    usr/lib/systemd/system/userconfig.service.d/10-kiddos-firstboot-diagnostics.conf \
    usr/bin/touch usr/bin/busybox \
    usr/lib/systemd/system/sysinit.target.wants/kiddos-boot-diagnostics.service \
    usr/lib/systemd/system/sysinit.target.wants/kiddos-boot-diagnostics.timer \
    usr/lib/systemd/system/rpp-wireless-health.service
cat "$OUT/unsquashfs-final.time"
FINAL_ROOT="$BUILD/final-root"
python3 "$SCRIPT_DIR/tests/factory-provisioning-test.py" --verify-packaged "$FINAL_ROOT" \
    | tee -a "$OUT/initialized-runtime-validation.txt"
python3 "$SCRIPT_DIR/tests/factory-boot-diagnostics-test.py" --verify-packaged "$FINAL_ROOT" \
    | tee -a "$OUT/diagnostics-validation.txt"
[[ -x "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/roms/.kiddos/kiddos-ui" ]]
[[ -x "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/roms/.kiddos/retropixel-server" ]]
cmp "$UI_BINARY" "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/roms/.kiddos/kiddos-ui"
cmp "$HARDWARE_BINARY" "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/roms/.kiddos/retropixel-server"
[[ -f "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/cores/gambatte_libretro.so" ]]
[[ "$(hash_file "$FINAL_ROOT/usr/share/kiddos-release/payload/rpp-wireless-persist/overlays/aircrack/lib/modules/$KERNEL_RELEASE/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko")" == "$AIRCRACK_SHA256" ]]
unsquashfs -ll "$BUILD/SYSTEM.final.squashfs" > "$BUILD/SYSTEM.final.list"
unsquashfs -l "$BUILD/SYSTEM.final.squashfs" usr/share/kiddos-release/payload > "$OUT/seed-payload-inventory.txt"
! rg -q '(^|/)usr/lib/systemd/system/webui\.service$|(^|/)usr/share/webui(/|$)' \
    "$BUILD/SYSTEM.final.list"
unsquashfs -lln "$BUILD/SYSTEM.final.squashfs" usr/cache/shadow | grep -Eq '^-{10} 0/0 +[0-9]+ .*usr/cache/shadow$'
unsquashfs -lln "$BUILD/SYSTEM.final.squashfs" usr/lib/dbus/dbus-daemon-launch-helper | grep -Eq '^-rwsr-x--- 0/81 +[0-9]+ .*usr/lib/dbus/dbus-daemon-launch-helper$'
[[ "$(md5sum "$BUILD/SYSTEM.final.squashfs" | awk '{print $1}')" == "$system_md5" ]]
[[ "$(MTOOLS_SKIP_CHECK=1 mtype -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::SYSTEM.MD5)" == "$system_md5  target/SYSTEM" ]]
[[ "$(hash_file "$STOCK_IMAGE")" == "$STOCK_SHA256" ]]
rm -f -- "$BUILD/SYSTEM.final.squashfs"

MTOOLS_SKIP_CHECK=1 mcopy -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" ::KERNEL "$BUILD/KERNEL"
MTOOLS_SKIP_CHECK=1 mcopy -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" "::$LINUX_DTB_NAME" "$BUILD/RPPOCKET.dtb"
kernel_sha=$(hash_file "$BUILD/KERNEL")
dtb_sha=$(hash_file "$BUILD/RPPOCKET.dtb")
[[ "$kernel_sha" == 3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be ]]
[[ "$dtb_sha" == "$expected_dtb_sha" ]]
for preserved in rppocket-uboot.dtb boot.ini extlinux/extlinux.conf KERNEL.md5; do
    MTOOLS_SKIP_CHECK=1 mcopy -i "${IMAGE}@@${SYSTEM_OFFSET_BYTES}" "::/$preserved" "$BUILD/final-preserved"
    MTOOLS_SKIP_CHECK=1 mcopy -i "${STOCK_IMAGE}@@${SYSTEM_OFFSET_BYTES}" "::/$preserved" "$BUILD/stock-preserved"
    cmp "$BUILD/final-preserved" "$BUILD/stock-preserved"
    rm -f -- "$BUILD/final-preserved" "$BUILD/stock-preserved"
done

output_sha=$(hash_file "$IMAGE")
compressed="$IMAGE.gz"
gzip -n -1 -c -- "$IMAGE" > "$compressed"
gzip -t -- "$compressed"
[[ "$(gzip -cd -- "$compressed" | sha256sum | awk '{print $1}')" == "$output_sha" ]]
compressed_sha=$(hash_file "$compressed")
git_commit=$(git -C "$ROOT" rev-parse HEAD)
git_status=$(git -C "$ROOT" status --porcelain=v1)
diff_sha=$(git -C "$ROOT" diff --binary HEAD | sha256sum | awk '{print $1}')
source_sha=$(find "$ROOT/device/working-ui" "$ROOT/device/hardware-service" \
    "$ROOT/device/shared" "$ROOT/firmware/boot" "$SCRIPT_DIR" \
    -type f ! -path "$ROOT/device/hardware-service/build/*" \
    ! -path '*/__pycache__/*' ! -name '*.pyc' -print0 \
    | sort -z | xargs -0 sha256sum | sha256sum | awk '{print $1}')
inventory_file="$FINAL_ROOT/usr/share/kiddos-release/payload/runtime-inventory.json"
inventory_sha=$(hash_file "$inventory_file")
inventory_count=$(python3 -c 'import json,sys; print(len(json.load(open(sys.argv[1]))["files"]))' "$inventory_file")
font_sha=$(hash_file "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf")
{
    printf 'product=KiddOS Christmas 2026\n'
    printf 'image=%s\n' "$(basename "$IMAGE")"
    printf 'image_sha256=%s\n' "$output_sha"
    printf 'image_bytes=%s\ncompressed_image=%s\ncompressed_sha256=%s\ntarget_card_bytes=%s\n' \
        "$(stat -c '%s' "$IMAGE")" "$(basename "$compressed")" "$compressed_sha" "$TEST_CARD_BYTES"
    printf 'stock_firmware=FunnyPlaying Retro Pixel Pocket V1.1.3\n'
    printf 'stock_path=%s\nstock_sha256=%s\n' "$STOCK_IMAGE" "$actual_stock"
    printf 'kernel_release=%s\nkernel_sha256=%s\ndtb_sha256=%s\n' "$KERNEL_RELEASE" "$kernel_sha" "$dtb_sha"
    printf 'aircrack_module_sha256=%s\naircrack_module_version=%s\naircrack_srcversion=%s\naircrack_vermagic=%s\n' \
        "$AIRCRACK_SHA256" "$AIRCRACK_VERSION" "$AIRCRACK_SRCVERSION" "$(modinfo -F vermagic "$AIRCRACK_MODULE")"
    printf 'aircrack_module_license=%s\naircrack_source_rebuild_claimed=false\n' "$(modinfo -F license "$AIRCRACK_MODULE")"
    printf 'kiddos_commit=%s\nkiddos_worktree_status_sha256=%s\nkiddos_diff_from_head_sha256=%s\n' \
        "$git_commit" "$(printf '%s' "$git_status" | sha256sum | awk '{print $1}')" "$diff_sha"
    printf 'release_source_tree_sha256=%s\n' "$source_sha"
    printf 'frontend_sha256=%s\nhardware_service_sha256=%s\ngambatte_sha256=%s\n' \
        "$(hash_file "$UI_BINARY")" "$(hash_file "$HARDWARE_BINARY")" \
        "$(hash_file "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/cores/gambatte_libretro.so")"
    printf 'payload_origin=%s\n' "$payload_origin"
    printf 'runtime_inventory_sha256=%s\nruntime_inventory_file_count=%s\n' "$inventory_sha" "$inventory_count"
    printf 'factory_font_size=%s\nfactory_font_sha256=%s\n' \
        "$(stat -c '%s' "$FINAL_ROOT/usr/share/kiddos-release/payload/storage/.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf")" "$font_sha"
    printf 'squashfs_tools=%s\nsource_date_epoch=%s\n' "$SQUASHFS_VERSION" "$SOURCE_DATE_EPOCH"
    printf 'partition_table_and_filesystems=validated\nimage_structure=validated\ndevice_bootability=not_tested\n'
    printf 'stock_webui=excluded\nfirstboot_storage_seed=after-stock-resize-completion-stock-userconfig-manifest-verified-atomic-retry\n'
    printf 'stock_userconfig=delay-updates-failure-checked-marker\n'
    printf 'initialized_runtime_validation=simulated-production-seeder-and-inventory-verified\n'
    if [[ -n "$RELEASE_LINUX_DTB" ]]; then
        printf 'small_card_storage_end=3GiB-for-7-to-under-8GiB-media\n'
    fi
    printf 'firstboot_wireless=stock-driver-on-initial-resize-boot; aircrack-armed-for-following-boot\n'
    printf 'firstboot_reboot=stock-resize-request-only; oneshot-completion-and-volatile-kiddos-startup-gate; no-extra-post-provision-reboot\n'
    printf 'persistent_diagnostics=credential-filtered-rotating-768KiB-plus-bounded-early-launcher-log\n'
    printf 'user_media_or_wifi_credentials_injected=false\n'
} > "$OUT/manifest.txt"
printf '%s  %s\n%s  %s\n' "$output_sha" "$(basename "$IMAGE")" \
    "$compressed_sha" "$(basename "$compressed")" > "$OUT/SHA256SUMS"

printf 'Output image: %s\nOutput size: %s bytes\nSHA-256: %s\n' \
    "$IMAGE" "$(stat -c '%s' "$IMAGE")" "$output_sha"
printf 'Preserved logs: %s/build.log and SquashFS resource timing reports\n' "$OUT"
printf 'PASS: pinned inputs, ARM64 payload, stock SYSTEM modifications, partition geometry, FAT32, ext4, SquashFS, Aircrack provenance and WebUI exclusion validated.\n'
printf 'NOTE: image-file structure validation is not device boot validation.\n'
BUILD_SUCCESS=true
