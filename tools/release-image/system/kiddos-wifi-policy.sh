#!/bin/sh
# Reset Wi-Fi radio to OFF on every boot unless overridden in unit tests.
set -eu

if [ -z "${KIDDOS_WIFI_POLICY_CONFIG:-}" ]; then
    CONFIG=/storage/.config/kiddos/wifi-enabled.conf
    if [ -d /storage/.config/kiddos ]; then
        printf 'wifi-enabled=0\n' > "$CONFIG.tmp.$$"
        chmod 0600 "$CONFIG.tmp.$$" 2>/dev/null || true
        mv -f "$CONFIG.tmp.$$" "$CONFIG"
    fi
    if [ -d /storage/.cache ]; then
        mkdir -p /storage/.cache/connman
        CONNMAN_SETTINGS=/storage/.cache/connman/settings
        if [ -f "$CONNMAN_SETTINGS" ]; then
            sed -i '/^\[WiFi\]/,/^\[/ s/^Enable=true$/Enable=false/' "$CONNMAN_SETTINGS" 2>/dev/null || true
        else
            printf '[global]\nOfflineMode=false\n\n[Wired]\nEnable=true\n\n[WiFi]\nEnable=false\nTethering=false\nTethering.Freq=2412\n\n[P2P]\nEnable=false\nTethering=false\nTethering.Freq=2412\n' > "$CONNMAN_SETTINGS.tmp.$$"
            chmod 0600 "$CONNMAN_SETTINGS.tmp.$$" 2>/dev/null || true
            mv -f "$CONNMAN_SETTINGS.tmp.$$" "$CONNMAN_SETTINGS"
        fi
    fi
else
    CONFIG="$KIDDOS_WIFI_POLICY_CONFIG"
fi

[ -f "$CONFIG" ] || exit 0
DIAGNOSTICS=${KIDDOS_BOOT_DIAGNOSTICS:-/usr/libexec/kiddos-boot-diagnostics}
diagnostic() {
    "$DIAGNOSTICS" event "wifi-policy $*" >/dev/null 2>&1 || true
}

preference=$(cat "$CONFIG")
if [ "$preference" = 'wifi-enabled=0' ]; then
    state=disable
elif [ "$preference" = 'wifi-enabled=1' ]; then
    state=enable
else
    echo 'KiddOS Wi-Fi preference is invalid; leaving ConnMan unchanged' >&2
    exit 1
fi

CONNMANCTL=${KIDDOS_CONNMANCTL:-/usr/bin/connmanctl}
diagnostic preference="$state" result=starting
"$CONNMANCTL" "$state" wifi
diagnostic preference="$state" result=applied
