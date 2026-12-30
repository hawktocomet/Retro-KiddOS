#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Apply the saved preference after ConnMan has registered Wi-Fi.
set -eu

if [ "${1:-}" != "--apply" ] || [ "$#" -ne 1 ]; then
    echo 'usage: kiddos-wifi-policy --apply' >&2
    exit 2
fi

CONFIG=${KIDDOS_WIFI_POLICY_CONFIG:-/storage/.config/kiddos/wifi-enabled.conf}
DIAGNOSTICS=${KIDDOS_BOOT_DIAGNOSTICS:-/usr/libexec/kiddos-boot-diagnostics}
CONNMANCTL=${KIDDOS_CONNMANCTL:-/usr/bin/connmanctl}
READY_ATTEMPTS=${KIDDOS_WIFI_READY_ATTEMPTS:-10}
READY_DELAY=${KIDDOS_WIFI_READY_DELAY_SECONDS:-1}

case "$READY_ATTEMPTS" in
    ''|*[!0-9]*) READY_ATTEMPTS=10 ;;
esac
if [ "$READY_ATTEMPTS" -lt 1 ]; then READY_ATTEMPTS=10; fi

diagnostic() {
    "$DIAGNOSTICS" event "wifi-policy $*" >/dev/null 2>&1 || true
}

if [ -f "$CONFIG" ]; then
    preference=$(cat "$CONFIG")
else
    # A missing preference means the factory default: Wi-Fi stays off.
    preference=wifi-enabled=0
fi

if [ "$preference" = 'wifi-enabled=0' ]; then
    state=disable
    expected_power=false
elif [ "$preference" = 'wifi-enabled=1' ]; then
    state=enable
    expected_power=true
else
    echo 'KiddOS Wi-Fi preference is invalid; leaving ConnMan unchanged' >&2
    diagnostic result=invalid-preference
    exit 1
fi

wifi_power() {
    printf '%s\n' "$1" | awk '
        $0 == "/net/connman/technology/wifi" { in_wifi=1; next }
        /^\/net\/connman\/technology\// { in_wifi=0 }
        in_wifi && $1 == "Powered" && $2 == "=" {
            print tolower($3)
            exit
        }
    '
}

wait_for_technology() {
    attempt=0
    while [ "$attempt" -lt "$READY_ATTEMPTS" ]; do
        output=$("$CONNMANCTL" technologies 2>/dev/null || true)
        if printf '%s\n' "$output" | grep -Fq '/net/connman/technology/wifi'; then
            return 0
        fi
        attempt=$((attempt + 1))
        if [ "$attempt" -lt "$READY_ATTEMPTS" ]; then
            sleep "$READY_DELAY"
        fi
    done
    return 1
}

wait_for_power() {
    expected=$1
    attempt=0
    while [ "$attempt" -lt "$READY_ATTEMPTS" ]; do
        output=$("$CONNMANCTL" technologies 2>/dev/null || true)
        actual=$(wifi_power "$output")
        if [ "$actual" = "$expected" ]; then
            return 0
        fi
        attempt=$((attempt + 1))
        if [ "$attempt" -lt "$READY_ATTEMPTS" ]; then
            sleep "$READY_DELAY"
        fi
    done
    return 1
}

diagnostic "preference=$state result=waiting-for-technology"
if ! wait_for_technology; then
    echo 'ConnMan Wi-Fi technology did not become ready' >&2
    diagnostic result=technology-timeout
    exit 1
fi

if ! "$CONNMANCTL" "$state" wifi; then
    echo "ConnMan could not $state Wi-Fi" >&2
    diagnostic "preference=$state result=command-failed"
    exit 1
fi

if ! wait_for_power "$expected_power"; then
    echo "ConnMan Wi-Fi did not report Powered=$expected_power" >&2
    diagnostic "preference=$state result=power-timeout"
    exit 1
fi

diagnostic "preference=$state result=ready"
