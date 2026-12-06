#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
STARTUP="$ROOT/firmware/boot/kiddos-early-start.sh"
HEALTH="$ROOT/tools/release-image/wireless/health-check.sh"

grep -Fq 'WIFI_CONFIG=/storage/.config/kiddos/wifi-enabled.conf' "$STARTUP"
grep -Fq 'wifi-enabled=0|wifi-enabled=1' "$STARTUP"
grep -Fq '"$WIFI_ACTION" wifi' "$STARTUP"
grep -Fq 'if [ "$WIFI_PREFERENCE" = wifi-enabled=0 ]; then' "$HEALTH"
grep -Fq 'wifi=disabled-by-parent' "$HEALTH"

disabled_line=$(grep -n -F 'if [ "$WIFI_PREFERENCE" = wifi-enabled=0 ]; then' \
    "$HEALTH" | cut -d: -f1)
missing_wifi_line=$(grep -n -F 'wifi-not-restored-after-grace' \
    "$HEALTH" | tail -n 1 | cut -d: -f1)
[[ -n "$disabled_line" && -n "$missing_wifi_line" &&
   "$disabled_line" -lt "$missing_wifi_line" ]]

echo 'PASS: intentional Wi-Fi disablement is applied at startup and exempted from recovery reconnect failures'
