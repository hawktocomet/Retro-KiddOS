#!/bin/sh
# Runs after the native overlay merge and before modules-load/USB udev binding.

set -u

STATE=/storage/.config/rpp-wireless-persist
SELECTOR=/storage/.cache/kernel-overlays/rpp-wireless-persist.conf
BOOT_ID=$(cat /proc/sys/kernel/random/boot_id 2>/dev/null || echo unknown)
LOG="$STATE/logs/state-machine.log"
DIAGNOSTICS=${KIDDOS_BOOT_DIAGNOSTICS:-/usr/libexec/kiddos-boot-diagnostics}
MODULES="/var/lib/modules/$(uname -r)"
log() {
    printf '%s boot=%s %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" "$*" >> "$LOG"
    "$DIAGNOSTICS" event "wireless-overlay $*" >/dev/null 2>&1 || true
}

# The first stock resize boot has no KiddOS state and uses the base module.
[ -d "$STATE" ] || exit 0

if [ ! -f "$SELECTOR" ]; then
    log "selection=none"
    exit 0
fi

overlay=$(cat "$SELECTOR" 2>/dev/null || true)
mode=$(cat "$STATE/desired" 2>/dev/null || true)
case "$mode" in
    marker)
        marker="$MODULES/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/rpp-persist-marker"
        [ -f "$marker" ] && result=present || result=missing
        log "selection-consumed mode=marker overlay=$overlay marker=$result"
        ;;
    aircrack)
        module="$MODULES/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
        actual=$(sha256sum "$module" 2>/dev/null | cut -d ' ' -f 1)
        expected=$(cat "$STATE/aircrack.sha256" 2>/dev/null || true)
        path=$(readlink -f "$module" 2>/dev/null || true)
        log "selection-consumed mode=aircrack overlay=$overlay module_path=$path hash=$actual expected=$expected"
        ;;
    *)
        log "selection-consumed mode=invalid:$mode overlay=$overlay"
        ;;
esac

mkdir -p "$STATE/consumed"
mv -f "$SELECTOR" "$STATE/consumed/$BOOT_ID.conf"
sync
exit 0
