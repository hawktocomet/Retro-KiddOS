#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
SERVICE="$ROOT/tools/release-image/system/kiddos-wifi-policy.service"
HOME="$ROOT/tools/release-image/system/kiddos-home.service"
TARGET="$ROOT/tools/release-image/system/kiddos.target"
SELECT="$ROOT/tools/release-image/systemd/rpp-wireless-select.service"
CONSUME="$ROOT/tools/release-image/systemd/rpp-wireless-consume.service"
HEALTH="$ROOT/tools/release-image/wireless/health-check.sh"

"$ROOT/tools/release-image/tests/wifi-policy-test.sh"
grep -Fq 'After=connman.service local-fs.target' "$SERVICE"
grep -Fq 'ExecStart=/usr/libexec/kiddos-wifi-policy' "$SERVICE"
grep -Fq 'Wants=kiddos-wifi-policy.service' "$TARGET"
! grep -Eq 'Requires=.*(kiddos-wifi-policy|wireless-health)' "$TARGET"
! grep -Eq 'After=.*(kiddos-wifi-policy|wireless-health)' "$HOME"
grep -Fq 'RequiresMountsFor=/storage' "$SELECT"
grep -Fq 'Before=kernel-overlays.service' "$SELECT"
grep -Fq 'Before=systemd-modules-load.service systemd-udev-trigger.service systemd-udevd.service' "$CONSUME"
grep -Fq 'wifi=disabled-by-parent' "$HEALTH"
grep -Fq 'wifi-not-restored-after-grace' "$HEALTH"

printf 'PASS: factory-disabled Wi-Fi policy cannot gate KiddOS Home; preselected driver runs before module loading\n'
