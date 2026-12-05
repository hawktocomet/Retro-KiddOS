#!/bin/sh
# Local, boot-only Aircrack selection and rollback. Never changes a loaded module.

set -eu
STATE=/storage/.config/rpp-wireless-persist
SELECTOR=/storage/.cache/kernel-overlays/rpp-wireless-persist.conf
EXPECTED_SHA=2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf
MODULE="$STATE/overlays/aircrack/lib/modules/4.4.189/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
LOG="$STATE/logs/operations.log"

log() {
    mkdir -p "$STATE/logs"
    printf '%s %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$*" >> "$LOG"
}

atomic_write() {
    target=$1
    value=$2
    tmp="$target.tmp.$$"
    printf '%s\n' "$value" > "$tmp" || return 1
    chmod 0600 "$tmp" 2>/dev/null || true
    mv -f "$tmp" "$target"
}

cmd=${1:-status}
case "$cmd" in
    status)
        printf 'kernel=%s\ndriver_version=%s\nsrcversion=%s\nmodule_path=%s\n' \
            "$(uname -r)" \
            "$(cat /sys/module/8188eu/version 2>/dev/null || echo missing)" \
            "$(cat /sys/module/8188eu/srcversion 2>/dev/null || echo missing)" \
            "$(readlink -f /lib/modules/$(uname -r)/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko 2>/dev/null || echo missing)"
        printf 'desired=%s\nattempt=%s\nhealthy=%s\nclean=%s\nselector=%s\n' \
            "$(cat "$STATE/desired" 2>/dev/null || echo stock)" \
            "$(cat "$STATE/attempt" 2>/dev/null || echo absent)" \
            "$(cat "$STATE/healthy" 2>/dev/null || echo absent)" \
            "$(cat "$STATE/clean" 2>/dev/null || echo absent)" \
            "$(test -e "$SELECTOR" && echo present || echo absent)"
        ;;
    arm-aircrack)
        [ "$(uname -r)" = 4.4.189 ] || { echo 'unsupported kernel' >&2; exit 2; }
        [ -f "$MODULE" ] || { echo 'Aircrack module is missing' >&2; exit 3; }
        actual=$(sha256sum "$MODULE" | cut -d ' ' -f 1)
        [ "$actual" = "$EXPECTED_SHA" ] || { echo 'Aircrack module checksum mismatch' >&2; exit 4; }
        [ ! -e "$STATE/attempt" ] || { echo 'active boot attempt exists; use normal rollback procedure first' >&2; exit 5; }
        [ ! -e "$SELECTOR" ] || { echo 'one-boot selector already exists' >&2; exit 6; }
        atomic_write "$STATE/desired" aircrack
        log "selection=armed mode=aircrack sha=$actual; applies on next boot"
        sync
        ;;
    rollback|select-stock)
        rm -f "$STATE/desired" "$SELECTOR" "$STATE/attempt" \
            "$STATE/healthy" "$STATE/clean" "$STATE/core-fail-count" \
            "$STATE/wifi-fail-count" "$STATE/wifi-stable-since"
        log 'rollback=armed mode=stock; applies on next boot'
        sync
        ;;
    *)
        echo "usage: $0 {status|arm-aircrack|rollback}" >&2
        exit 2
        ;;
esac
