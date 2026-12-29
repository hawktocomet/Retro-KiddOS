#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Manual development-only probe; does not change the installed RetroArch/UI.
set -eu
test "$#" -eq 2 || { echo "usage: $0 /tmp/kiddos-egl-probe.so /path/to/snes-rom.sfc" >&2; exit 2; }
LIB="$1"
ROM="$2"
test -r "$LIB" && test -r "$ROM"
if pidof retroarch >/dev/null 2>&1; then
    echo "Return to KiddOS Home before running the probe." >&2
    exit 1
fi
if ! systemctl is-active --quiet kiddos-home.service; then
    echo "KiddOS Home must be active before the probe." >&2
    exit 1
fi
WORK="$(mktemp -d /tmp/kiddos-egl-test.XXXXXX)"
STOPPED=0
cleanup() {
    if [ "$STOPPED" = 1 ]; then
        systemctl start kiddos-home.service || echo "Restart KiddOS Home manually."
    fi
    echo "Isolated probe files and log: $WORK"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP
mkdir "$WORK/saves" "$WORK/states" "$WORK/config"
cp "$ROM" "$WORK/kiddos-probe.sfc"
cp /storage/.config/retroarch/retroarch.cfg "$WORK/retroarch.cfg"
cat > "$WORK/override.cfg" <<EOF
config_save_on_exit = "false"
auto_overrides_enable = "false"
game_specific_options = "false"
global_core_options = "true"
core_options_path = "$WORK/core-options.opt"
rgui_config_directory = "$WORK/config"
config_directory = "$WORK/config"
savefile_directory = "$WORK/saves"
savestate_directory = "$WORK/states"
savestate_auto_load = "false"
savestate_auto_save = "false"
sort_savefiles_enable = "false"
sort_savestates_enable = "false"
history_list_enable = "false"
content_runtime_log = "false"
content_runtime_log_aggregate = "false"
input_overlay_enable = "false"
EOF
STOPPED=1
systemctl stop kiddos-home.service
echo "Running scratch copy for 12 seconds; look for a navy card with a blue bar."
set +e
HOME="$WORK" XDG_CONFIG_HOME="$WORK/config" ALSA_CONFIG_PATH=/storage/.config/kiddos/alsa-output.conf \
    KIDDOS_EGL_PROBE=1 LD_PRELOAD="$LIB" timeout -k 3 -s INT 12 \
    /usr/bin/retroarch --config "$WORK/retroarch.cfg" \
    --appendconfig "$WORK/override.cfg" \
    -L /usr/lib/libretro/snes9x_libretro.so "$WORK/kiddos-probe.sfc" \
    > "$WORK/probe.log" 2>&1
result=$?
set -e
grep -E 'KiddOS EGL probe|error while loading shared libraries|GLIBC_' "$WORK/probe.log" | tail -10 || true
echo "Probe process exit: $result (timeout is expected)"
