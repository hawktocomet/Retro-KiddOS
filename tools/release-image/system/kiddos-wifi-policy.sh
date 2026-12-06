#!/bin/sh
# Apply the parent-selected Wi-Fi radio state after ConnMan starts.
set -eu

CONFIG=${KIDDOS_WIFI_POLICY_CONFIG:-/storage/.config/kiddos/wifi-enabled.conf}
[ -f "$CONFIG" ] || exit 0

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
"$CONNMANCTL" "$state" wifi
