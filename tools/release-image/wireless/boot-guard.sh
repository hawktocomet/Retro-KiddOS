#!/bin/sh
# Runs before kernel-overlays.service. Selects one overlay for this boot only.

set -u

STORAGE_ROOT=${KIDDOS_WIRELESS_STORAGE_ROOT:-/storage}
STATE="$STORAGE_ROOT/.config/rpp-wireless-persist"
OVERLAYS="$STORAGE_ROOT/.cache/kernel-overlays"
SELECTOR="$OVERLAYS/rpp-wireless-persist.conf"
BOOT_ID=${KIDDOS_WIRELESS_BOOT_ID:-$(cat /proc/sys/kernel/random/boot_id 2>/dev/null || echo unknown)}
LOG="$STATE/logs/state-machine.log"
DIAGNOSTICS=${KIDDOS_BOOT_DIAGNOSTICS:-/usr/libexec/kiddos-boot-diagnostics}
BOOTSTRAP="$STORAGE_ROOT/.kiddos-wireless-bootstrap"
BOOTSTRAP_LOG=${KIDDOS_WIRELESS_BOOTSTRAP_LOG:-/run/kiddos-wireless-bootstrap.log}
RESIZE_MARKER="$STORAGE_ROOT/.please_resize_me"
RESIZE_GATE=${KIDDOS_WIRELESS_RESIZE_GATE:-/run/kiddos-resize-in-progress}
PAYLOAD_STATE=${KIDDOS_WIRELESS_PAYLOAD_STATE:-/usr/share/kiddos-release/payload/rpp-wireless-persist}
KERNEL_RELEASE=${KIDDOS_WIRELESS_KERNEL_RELEASE:-$(uname -r)}

atomic_write() {
    target=$1
    value=$2
    tmp="$target.tmp.$$"
    printf '%s\n' "$value" > "$tmp" || return 1
    chmod 0600 "$tmp" 2>/dev/null || true
    mv -f "$tmp" "$target"
}

log() {
    if [ -d "$STATE" ]; then
        printf '%s boot=%s %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" "$*" >> "$LOG"
    fi
    "$DIAGNOSTICS" event "wireless-selection $*" >/dev/null 2>&1 || true
}

# Keep the first resize boot on the stock module. Persist only a root-level
# bootstrap token; creating .config here would make the stock resize script
# refuse the first expansion. On the following boot, preseed the selected
# module before kernel-overlays runs, even though normal KiddOS seeding is later.
if [ ! -d "$STATE" ]; then
    if [ -e "$RESIZE_MARKER" ] || [ -e "$RESIZE_GATE" ]; then
        mode=$(cat "$PAYLOAD_STATE/desired" 2>/dev/null || true)
        if [ "$mode" = aircrack ] && atomic_write "$BOOTSTRAP" "$mode"; then
            sync
            "$DIAGNOSTICS" event wireless-selection=stock-resize-boot bootstrap=armed \
                >/dev/null 2>&1 || true
        else
            "$DIAGNOSTICS" event wireless-selection=stock-resize-boot bootstrap=unavailable \
                >/dev/null 2>&1 || true
        fi
        printf '%s boot=%s decision=stock-resize-boot\n' \
            "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" \
            >> "$BOOTSTRAP_LOG" 2>/dev/null || true
        exit 0
    fi

    if [ -s "$BOOTSTRAP" ]; then
        mode=$(cat "$BOOTSTRAP" 2>/dev/null || true)
        source_hash="$PAYLOAD_STATE/aircrack.sha256"
        source_module="$PAYLOAD_STATE/overlays/aircrack/lib/modules/$KERNEL_RELEASE/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
        expected=$(cat "$source_hash" 2>/dev/null || true)
        actual=$(sha256sum "$source_module" 2>/dev/null | cut -d ' ' -f 1)
        if [ "$mode" = aircrack ] && [ -n "$expected" ] && [ "$actual" = "$expected" ]; then
            temporary="$STORAGE_ROOT/.config/rpp-wireless-persist.bootstrap.$$"
            destination="$temporary/overlays/aircrack/lib/modules/$KERNEL_RELEASE/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
            if mkdir -p "$(dirname "$destination")" "$temporary/logs" "$temporary/consumed" && \
               cp "$source_module" "$destination" && \
               atomic_write "$temporary/aircrack.sha256" "$expected" && \
               atomic_write "$temporary/desired" aircrack; then
                chmod 0644 "$destination"
                sync
                if mv "$temporary" "$STATE"; then
                    sync
                    rm -f "$BOOTSTRAP"
                    sync
                    "$DIAGNOSTICS" event wireless-bootstrap=installed mode=aircrack \
                        module_sha256="$expected" >/dev/null 2>&1 || true
                else
                    rm -rf "$temporary"
                    "$DIAGNOSTICS" event wireless-bootstrap=failed reason=state-publish \
                        >/dev/null 2>&1 || true
                    exit 0
                fi
            else
                rm -rf "$temporary"
                "$DIAGNOSTICS" event wireless-bootstrap=failed reason=module-copy-or-state-write \
                    >/dev/null 2>&1 || true
                exit 0
            fi
        else
            rm -f "$BOOTSTRAP"
            sync
            "$DIAGNOSTICS" event wireless-bootstrap=discarded reason=invalid-payload \
                >/dev/null 2>&1 || true
            exit 0
        fi
    else
        "$DIAGNOSTICS" event wireless-selection=stock-no-release-state >/dev/null 2>&1 || true
        printf '%s boot=%s decision=stock-no-release-wireless-state\n' \
            "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" \
            >> "$BOOTSTRAP_LOG" 2>/dev/null || true
        exit 0
    fi
fi

mkdir -p "$STATE/logs" "$STATE/consumed" || exit 1
# A stale selector must never survive into the native overlay glob.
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
            "$STATE/wifi-stable-since" "$STATE/force-health-fail" "$STATE/test-wifi-missing" \
            "$BOOTSTRAP"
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
        hash=$(sha256sum "$module" 2>/dev/null | cut -d ' ' -f 1)
        expected=$(cat "$STATE/aircrack.sha256" 2>/dev/null || true)
        if [ ! -f "$module" ] || [ -z "$expected" ] || [ "$hash" != "$expected" ]; then
            rm -f "$STATE/desired"
            log "decision=invalid-aircrack-overlay hash=$hash expected=$expected; disarmed"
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

# Record the attempt before publishing the selector. A reset in between falls back to stock.
atomic_write "$STATE/attempt" "$BOOT_ID" || exit 1
printf '%s\n' "$overlay" > "$SELECTOR.tmp.$$" || exit 1
chmod 0600 "$SELECTOR.tmp.$$" 2>/dev/null || true
mv -f "$SELECTOR.tmp.$$" "$SELECTOR" || exit 1
sync
log "decision=selected mode=$mode overlay=$overlay"
rm -f "$BOOTSTRAP"
sync
exit 0
