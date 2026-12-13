#!/bin/sh
# Select the preprovisioned wireless overlay before the native overlay merge.

set -u

STORAGE_ROOT=${KIDDOS_WIRELESS_STORAGE_ROOT:-/storage}
STATE="$STORAGE_ROOT/.config/rpp-wireless-persist"
OVERLAYS="$STORAGE_ROOT/.cache/kernel-overlays"
SELECTOR="$OVERLAYS/rpp-wireless-persist.conf"
BOOT_ID=${KIDDOS_WIRELESS_BOOT_ID:-$(cat /proc/sys/kernel/random/boot_id 2>/dev/null || echo unknown)}
LOG="$STATE/logs/state-machine.log"
DIAGNOSTICS=${KIDDOS_BOOT_DIAGNOSTICS:-/usr/libexec/kiddos-boot-diagnostics}
KERNEL_RELEASE=${KIDDOS_WIRELESS_KERNEL_RELEASE:-$(uname -r)}

atomic_write() {
    target=$1
    value=$2
    temporary="$target.tmp.$$"
    printf '%s\n' "$value" > "$temporary" || return 1
    chmod 0600 "$temporary" 2>/dev/null || true
    mv -f "$temporary" "$target"
}

log() {
    if [ -d "$STATE" ]; then
        printf '%s boot=%s %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" \
            "$BOOT_ID" "$*" >> "$LOG"
    fi
    "$DIAGNOSTICS" event "wireless-selection $*" >/dev/null 2>&1 || true
}

if [ ! -d "$STATE" ]; then
    "$DIAGNOSTICS" event wireless-selection=stock-no-release-state \
        >/dev/null 2>&1 || true
    exit 0
fi

mkdir -p "$STATE/logs" "$STATE/consumed" "$OVERLAYS" || exit 1
if ! rm -f "$SELECTOR"; then
    log "decision=error selector-removal-failed"
    exit 1
fi

previous=$(cat "$STATE/attempt" 2>/dev/null || true)
if [ -n "$previous" ]; then
    previous_healthy=$(cat "$STATE/healthy" 2>/dev/null || true)
    previous_clean=$(cat "$STATE/clean" 2>/dev/null || true)
    if [ "$previous_healthy" = "$previous" ] && [ "$previous_clean" = "$previous" ]; then
        log "decision=previous-clean-success previous=$previous"
    else
        log "decision=unclean-fallback previous=$previous healthy=$previous_healthy clean=$previous_clean"
        rm -f "$STATE/desired" "$STATE/healthy" "$STATE/clean" \
            "$STATE/attempt" "$STATE/core-fail-count" "$STATE/wifi-fail-count" \
            "$STATE/wifi-stable-since" "$STATE/force-health-fail" \
            "$STATE/test-wifi-missing"
        sync
        exit 0
    fi
fi

rm -f "$STATE/attempt" "$STATE/healthy" "$STATE/clean" \
    "$STATE/core-fail-count" "$STATE/wifi-fail-count" "$STATE/wifi-stable-since"

mode=$(cat "$STATE/desired" 2>/dev/null || true)
case "$mode" in
    marker)
        overlay="$STATE/overlays/marker"
        marker="$overlay/lib/modules/$KERNEL_RELEASE/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/rpp-persist-marker"
        if [ ! -f "$marker" ]; then
            rm -f "$STATE/desired"
            log "decision=invalid-marker-overlay; disarmed"
            sync
            exit 0
        fi
        ;;
    aircrack)
        overlay="$STATE/overlays/aircrack"
        module="$overlay/lib/modules/$KERNEL_RELEASE/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
        expected=$(cat "$STATE/aircrack.sha256" 2>/dev/null || true)
        actual=$(sha256sum "$module" 2>/dev/null | cut -d ' ' -f 1)
        if [ ! -f "$module" ] || [ -z "$expected" ] || [ "$actual" != "$expected" ]; then
            rm -f "$STATE/desired"
            log "decision=invalid-aircrack-overlay hash=$actual expected=$expected; disarmed"
            sync
            exit 0
        fi
        ;;
    ''|stock)
        rm -f "$STATE/desired"
        log "decision=stock-no-persistent-selection"
        exit 0
        ;;
    *)
        rm -f "$STATE/desired"
        log "decision=invalid-desired-mode mode=$mode; disarmed"
        sync
        exit 0
        ;;
esac

atomic_write "$STATE/attempt" "$BOOT_ID" || exit 1
printf '%s\n' "$overlay" > "$SELECTOR.tmp.$$" || exit 1
chmod 0600 "$SELECTOR.tmp.$$" 2>/dev/null || true
mv -f "$SELECTOR.tmp.$$" "$SELECTOR" || exit 1
sync
log "decision=selected mode=$mode overlay=$overlay"
exit 0
