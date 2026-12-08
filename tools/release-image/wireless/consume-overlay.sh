#!/bin/sh
# Records the selected module after KiddOS target activation; it does not select or load drivers.

set -u

STORAGE_ROOT=${KIDDOS_WIRELESS_STORAGE_ROOT:-/storage}
STATE="$STORAGE_ROOT/.config/rpp-wireless-persist"
SELECTOR="$STORAGE_ROOT/.cache/kernel-overlays/rpp-wireless-persist.conf"
BOOT_ID=${KIDDOS_WIRELESS_BOOT_ID:-$(cat /proc/sys/kernel/random/boot_id 2>/dev/null || echo unknown)}
LOG="$STATE/logs/state-machine.log"
MODULES="/var/lib/modules/$(uname -r)"
log() {
    printf '%s boot=%s %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" "$*" >> "$LOG"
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
# boot-guard creates and syncs a fresh selector on each boot. This consumed
# copy and state log are diagnostic only. Recovery decisions use the
# already-synced attempt markers written by boot-guard, health-check, and
# clean-shutdown; this recorder needs no global or per-event fsync.
exit 0
