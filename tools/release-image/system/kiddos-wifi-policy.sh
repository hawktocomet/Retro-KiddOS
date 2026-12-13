#!/bin/sh
# Apply the parent-selected Wi-Fi radio state after ConnMan starts.
set -eu

CONFIG=${KIDDOS_WIFI_POLICY_CONFIG:-/storage/.config/kiddos/wifi-enabled.conf}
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
