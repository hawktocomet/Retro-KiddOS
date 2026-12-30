#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
SCRIPT="$ROOT/tools/release-image/system/kiddos-wifi-policy.sh"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
CONFIG="$TEMP/wifi-enabled.conf"
CALLS="$TEMP/calls"
COUNTER="$TEMP/technology-count"
POWER="$TEMP/power"
CONNMANCTL="$TEMP/connmanctl"
cat > "$CONNMANCTL" <<'EOF'
#!/bin/sh
case "$1" in
    technologies)
        count=$(cat "$KIDDOS_TEST_TECHNOLOGY_COUNT" 2>/dev/null || printf '0')
        count=$((count + 1))
        printf '%s\n' "$count" > "$KIDDOS_TEST_TECHNOLOGY_COUNT"
        printf 'technologies %s\n' "$count" >> "$KIDDOS_TEST_CALLS"
        if [ "$count" -ge "$KIDDOS_TEST_READY_AFTER" ]; then
            printf '/net/connman/technology/wifi\n  Powered = %s\n' \
                "$(cat "$KIDDOS_TEST_POWER")"
        fi
        ;;
    enable|disable)
        printf '%s\n' "$1 $2" >> "$KIDDOS_TEST_CALLS"
        if [ "$1" = enable ]; then
            printf 'true\n' > "$KIDDOS_TEST_POWER"
        else
            printf 'false\n' > "$KIDDOS_TEST_POWER"
        fi
        ;;
    *) exit 2 ;;
esac
EOF
chmod +x "$CONNMANCTL"
export KIDDOS_WIFI_POLICY_CONFIG="$CONFIG"
export KIDDOS_CONNMANCTL="$CONNMANCTL"
export KIDDOS_BOOT_DIAGNOSTICS=/bin/true
export KIDDOS_TEST_CALLS="$CALLS"
export KIDDOS_TEST_TECHNOLOGY_COUNT="$COUNTER"
export KIDDOS_TEST_POWER="$POWER"
export KIDDOS_WIFI_READY_ATTEMPTS=5
export KIDDOS_WIFI_READY_DELAY_SECONDS=0.01

printf 'wifi-enabled=0\n' > "$CONFIG"
printf 'false\n' > "$POWER"
export KIDDOS_TEST_READY_AFTER=3
sh "$SCRIPT" --apply
[[ "$(cat "$CONFIG")" == 'wifi-enabled=0' ]]
[[ "$(cat "$COUNTER")" -ge 3 ]]
grep -Fxq 'disable wifi' "$CALLS"

: > "$CALLS"
: > "$COUNTER"
printf 'false\n' > "$POWER"
printf 'wifi-enabled=1\n' > "$CONFIG"
export KIDDOS_TEST_READY_AFTER=1
sh "$SCRIPT" --apply
[[ "$(cat "$CONFIG")" == 'wifi-enabled=1' ]]
grep -Fxq 'enable wifi' "$CALLS"
[[ "$(cat "$POWER")" == 'true' ]]

: > "$CALLS"
: > "$COUNTER"
printf 'true\n' > "$POWER"
export KIDDOS_WIFI_POLICY_CONFIG="$TEMP/missing.conf"
sh "$SCRIPT" --apply
[[ ! -e "$TEMP/missing.conf" ]]
grep -Fxq 'disable wifi' "$CALLS"

: > "$CALLS"
: > "$COUNTER"
export KIDDOS_WIFI_POLICY_CONFIG="$CONFIG"
printf 'wifi-enabled=0\nwifi-enabled=1\n' > "$CONFIG"
if sh "$SCRIPT" --apply 2>/dev/null; then
    echo 'invalid Wi-Fi preference was accepted' >&2
    exit 1
fi
[[ ! -s "$CALLS" ]]

: > "$CALLS"
: > "$COUNTER"
printf 'wifi-enabled=1\n' > "$CONFIG"
export KIDDOS_TEST_READY_AFTER=99
export KIDDOS_WIFI_READY_ATTEMPTS=2
if sh "$SCRIPT" --apply 2>/dev/null; then
    echo 'missing ConnMan Wi-Fi technology was accepted' >&2
    exit 1
fi
[[ "$(cat "$COUNTER")" -eq 2 ]]
if grep -Eq '^(enable|disable) wifi$' "$CALLS"; then
    echo 'ConnMan power was changed without a ready Wi-Fi technology' >&2
    exit 1
fi

echo 'PASS: on-demand Wi-Fi policy preserves preferences, waits for technology and power readiness, and fails closed on timeout'
