#!/bin/sh
# Local health gate. ConnMan Wi-Fi gets a 20-minute initial grace and 2-minute stability window.

set -u

STORAGE_ROOT=${KIDDOS_HEALTH_STORAGE_ROOT:-/storage}
STATE="$STORAGE_ROOT/.config/rpp-wireless-persist"
LOG="$STATE/logs/state-machine.log"
PROC_ROOT=${KIDDOS_HEALTH_PROC_ROOT:-/proc}
SYS_ROOT=${KIDDOS_HEALTH_SYS_ROOT:-/sys}
MODULE_ROOT=${KIDDOS_HEALTH_MODULE_ROOT:-/lib/modules}
SYSTEMCTL=${KIDDOS_SYSTEMCTL:-/usr/bin/systemctl}
CONNMANCTL=${KIDDOS_CONNMANCTL:-/usr/bin/connmanctl}
INVENTORY=${KIDDOS_HEALTH_INVENTORY:-/usr/share/kiddos-release/payload/runtime-inventory.json}
DEFER_LOG=${KIDDOS_HEALTH_DEFER_LOG:-/run/kiddos-wireless-health.log}
BOOT_ID=$(cat "$PROC_ROOT/sys/kernel/random/boot_id" 2>/dev/null || echo unknown)
STOCK_SHA=${KIDDOS_HEALTH_STOCK_SHA:-ff7eb47aeb6d909c1d5131a038438e3513bcf109b054f830fd95ee513cc1bc04}
STOCK_SRC=${KIDDOS_HEALTH_STOCK_SRC:-CD7C1E43289D320AB2DDD45}
STOCK_VERSION=${KIDDOS_HEALTH_STOCK_VERSION:-v5.2.2.3_24783.20171030}
AIRCRACK_SHA=${KIDDOS_HEALTH_AIRCRACK_SHA:-2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf}
AIRCRACK_SRC=${KIDDOS_HEALTH_AIRCRACK_SRC:-533BB7E5866E52F63B9ACCB}
AIRCRACK_VERSION=${KIDDOS_HEALTH_AIRCRACK_VERSION:-v5.3.9_28540.20180627}
WIFI_GRACE_SEC=${RPP_WIFI_GRACE_SEC:-1200}
WIFI_STABLE_SEC=120
WIFI_FAIL_CHECKS=6
CORE_FAIL_CHECKS=3
DIAGNOSTICS=${KIDDOS_BOOT_DIAGNOSTICS:-/usr/libexec/kiddos-boot-diagnostics}

log() {
    printf '%s boot=%s %s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" "$*" >> "$LOG"
    "$DIAGNOSTICS" event "wireless-health $*" >/dev/null 2>&1 || true
}
wifi_online() {
    "$CONNMANCTL" services 2>/dev/null | /bin/grep -Eq '^[*]AO.*wifi_'
}
atomic_write() {
    target=$1
    value=$2
    tmp="$target.tmp.$$"
    printf '%s\n' "$value" > "$tmp" || return 1
    chmod 0600 "$tmp" 2>/dev/null || true
    mv -f "$tmp" "$target"
}
fail_and_reboot() {
    reason=$1
    log "rollback=begin reason=$reason"
    printf '%s boot=%s reason=%s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" "$reason" >> "$STATE/logs/rollback.log"
    rm -f "$STATE/desired" /storage/.cache/kernel-overlays/rpp-wireless-persist.conf \
        "$STATE/attempt" "$STATE/healthy" "$STATE/clean" "$STATE/force-health-fail" \
        "$STATE/core-fail-count" "$STATE/wifi-fail-count" "$STATE/wifi-stable-since" \
        "$STATE/test-wifi-missing"
    sync
    "$SYSTEMCTL" reboot --no-block
    exit 1
}

# Wireless rollback is unsafe while the application inventory is still being
# initialized. The seeder publishes this exact manifest-bound marker last.
inventory_sha=$(sha256sum "$INVENTORY" 2>/dev/null | cut -d ' ' -f 1)
expected_seed_marker=$(printf 'seed-version=2\npayload-inventory-sha256=%s\n' "$inventory_sha")
actual_seed_marker=$(cat "$STORAGE_ROOT/.config/kiddos/release-seed-complete" 2>/dev/null || true)
if [ -z "$inventory_sha" ] || [ "$actual_seed_marker" != "$expected_seed_marker" ]; then
    "$DIAGNOSTICS" event wireless-health=deferred reason=release-seed-incomplete >/dev/null 2>&1 || true
    printf '%s boot=%s health=deferred reason=release-seed-incomplete\n' \
        "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" "$BOOT_ID" >> "$DEFER_LOG"
    exit 0
fi

attempt=$(cat "$STATE/attempt" 2>/dev/null || true)
if [ "$attempt" != "$BOOT_ID" ]; then exit 0; fi
mode=$(cat "$STATE/desired" 2>/dev/null || true)
if [ -z "$mode" ]; then exit 0; fi

if [ -f "$STATE/force-health-fail" ]; then
    fail_and_reboot "forced-marker-health-test"
fi

version=$(cat "$SYS_ROOT/module/8188eu/version" 2>/dev/null || true)
srcversion=$(cat "$SYS_ROOT/module/8188eu/srcversion" 2>/dev/null || true)
kernel_release=${KIDDOS_HEALTH_KERNEL_RELEASE:-$(uname -r)}
module="$MODULE_ROOT/$kernel_release/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
module_path=$(readlink -f "$module" 2>/dev/null || true)
module_sha=$(sha256sum "$module" 2>/dev/null | cut -d ' ' -f 1)
usb_driver=$(readlink -f "$SYS_ROOT/bus/usb/devices/1-1:1.0/driver" 2>/dev/null || true)
interfaces_ok=false
[ -e "$SYS_ROOT/class/net/wlan0" ] && [ -e "$SYS_ROOT/class/net/p2p0" ] && interfaces_ok=true
services_ok=true
for unit in sshd.service connman.service kiddos-ui.service kiddos-hardware.service; do
    if ! "$SYSTEMCTL" is-active --quiet "$unit"; then services_ok=false; fi
done

case "$mode" in
    marker)
        expected_sha=$STOCK_SHA
        expected_src=$STOCK_SRC
        expected_version=$STOCK_VERSION
        expected_path=/usr/lib/kernel-overlays/base/lib/modules/$kernel_release/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko
        marker=/var/lib/modules/$kernel_release/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/rpp-persist-marker
        [ -f "$marker" ] || interfaces_ok=false
        ;;
    aircrack)
        expected_sha=$AIRCRACK_SHA
        expected_src=$AIRCRACK_SRC
        expected_version=$AIRCRACK_VERSION
        expected_path="$STATE/overlays/aircrack/lib/modules/$kernel_release/kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
        ;;
    *) fail_and_reboot "invalid-mode-$mode" ;;
esac

driver_ok=false
if [ "$module_sha" = "$expected_sha" ] && [ "$srcversion" = "$expected_src" ] && \
   [ "$version" = "$expected_version" ] && [ "$module_path" = "$expected_path" ]; then
    driver_ok=true
fi
usb_ok=false
case "$mode:$usb_driver" in
    marker:*/drivers/rtl8188eu) usb_ok=true ;;
    aircrack:*/drivers/8188eu) usb_ok=true ;;
esac
core_ok=false
if [ "$driver_ok" = true ] && [ "$usb_ok" = true ] && [ "$interfaces_ok" = true ] && [ "$services_ok" = true ]; then
    core_ok=true
fi

if [ "$core_ok" != true ]; then
    count=$(cat "$STATE/core-fail-count" 2>/dev/null || echo 0)
    case "$count" in *[!0-9]*|'') count=0 ;; esac
    count=$((count + 1))
    atomic_write "$STATE/core-fail-count" "$count"
    log "health=core-fail count=$count mode=$mode driver=$driver_ok usb=$usb_ok interfaces=$interfaces_ok services=$services_ok path=$module_path sha=$module_sha version=$version srcversion=$srcversion"
    if [ "$count" -ge "$CORE_FAIL_CHECKS" ]; then fail_and_reboot "core-health-failed"; fi
    exit 0
fi
rm -f "$STATE/core-fail-count"

# A parent-requested radio-off state is a valid offline configuration. Keep
# the driver/service health gate, but do not wait for Wi-Fi association or
# roll back/reboot merely because Wi-Fi was intentionally disabled.
WIFI_PREFERENCE_CONFIG="$STORAGE_ROOT/.config/kiddos/wifi-enabled.conf"
WIFI_PREFERENCE=$(cat "$WIFI_PREFERENCE_CONFIG" 2>/dev/null || true)
if [ "$WIFI_PREFERENCE" = wifi-enabled=0 ]; then
    atomic_write "$STATE/healthy" "$BOOT_ID"
    rm -f "$STATE/wifi-fail-count" "$STATE/wifi-stable-since"
    log "health=PASS mode=$mode wifi=disabled-by-parent driver=$module_sha usb=$usb_driver services=active"
    sync
    exit 0
fi

# Once a boot is healthy, a later brief AP drop does not disarm the driver.
if [ "$(cat "$STATE/healthy" 2>/dev/null || true)" = "$BOOT_ID" ]; then
    log "health=already-passed mode=$mode wifi=$(wifi_online && echo online || echo unavailable)"
    exit 0
fi

wifi_online=false
if wifi_online; then
    wifi_online=true
fi
if [ "$wifi_online" = true ]; then
    now=$(date +%s)
    stable_since=$(cat "$STATE/wifi-stable-since" 2>/dev/null || true)
    case "$stable_since" in *[!0-9]*|'') stable_since=$now; atomic_write "$STATE/wifi-stable-since" "$now" ;; esac
    stable=$((now - stable_since))
    if [ "$stable" -ge "$WIFI_STABLE_SEC" ]; then
        atomic_write "$STATE/healthy" "$BOOT_ID"
        rm -f "$STATE/wifi-fail-count"
        log "health=PASS mode=$mode stable_wifi_seconds=$stable driver=$module_sha usb=$usb_driver services=active"
        sync
        exit 0
    fi
    log "health=wifi-stabilizing mode=$mode seconds=$stable required=$WIFI_STABLE_SEC"
    exit 0
fi

rm -f "$STATE/wifi-stable-since"
uptime=$(cut -d . -f 1 "$PROC_ROOT/uptime" 2>/dev/null || echo 0)
case "$uptime" in *[!0-9]*|'') uptime=0 ;; esac
if [ "$uptime" -lt "$WIFI_GRACE_SEC" ]; then
    log "health=wifi-grace mode=$mode uptime=$uptime grace=$WIFI_GRACE_SEC driver=healthy-core"
    exit 0
fi

count=$(cat "$STATE/wifi-fail-count" 2>/dev/null || echo 0)
case "$count" in *[!0-9]*|'') count=0 ;; esac
count=$((count + 1))
atomic_write "$STATE/wifi-fail-count" "$count"
log "health=wifi-missing-after-grace count=$count mode=$mode uptime=$uptime grace=$WIFI_GRACE_SEC driver=healthy-core"
if [ "$count" -ge "$WIFI_FAIL_CHECKS" ]; then fail_and_reboot "wifi-not-restored-after-grace"; fi
exit 0
