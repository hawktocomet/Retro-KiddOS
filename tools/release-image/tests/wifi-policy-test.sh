#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
SCRIPT="$ROOT/tools/release-image/system/kiddos-wifi-policy.sh"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
CONFIG="$TEMP/wifi-enabled.conf"
CALLS="$TEMP/calls"
CONNMANCTL="$TEMP/connmanctl"
cat > "$CONNMANCTL" <<'EOF'
#!/bin/sh
printf '%s %s\n' "$1" "$2" >> "$KIDDOS_WIFI_TEST_CALLS"
EOF
chmod +x "$CONNMANCTL"
export KIDDOS_WIFI_TEST_CALLS="$CALLS"
export KIDDOS_WIFI_POLICY_CONFIG="$CONFIG"
export KIDDOS_CONNMANCTL="$CONNMANCTL"
export KIDDOS_BOOT_DIAGNOSTICS=/bin/true

sh "$SCRIPT"
[[ ! -e "$CALLS" ]]
printf 'wifi-enabled=0\n' > "$CONFIG"
sh "$SCRIPT"
[[ "$(cat "$CALLS")" == 'disable wifi' ]]
printf 'wifi-enabled=1\n' > "$CONFIG"
sh "$SCRIPT"
[[ "$(tail -n 1 "$CALLS")" == 'enable wifi' ]]
printf 'wifi-enabled=0\nwifi-enabled=1\n' > "$CONFIG"
if sh "$SCRIPT" 2>/dev/null; then
    echo 'invalid Wi-Fi preference was accepted' >&2
    exit 1
fi
[[ "$(wc -l < "$CALLS")" -eq 2 ]]
echo 'PASS: release Wi-Fi policy applies valid state and ignores missing config'
