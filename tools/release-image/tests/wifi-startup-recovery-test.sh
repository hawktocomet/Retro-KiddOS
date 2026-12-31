#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
SERVICE="$ROOT/tools/release-image/system/kiddos-wifi-policy.service"
HOME="$ROOT/tools/release-image/system/kiddos-home.service"
TARGET="$ROOT/tools/release-image/system/kiddos.target"
SELECT="$ROOT/tools/release-image/systemd/rpp-wireless-select.service"
CONSUME="$ROOT/tools/release-image/systemd/rpp-wireless-consume.service"
HEALTH="$ROOT/tools/release-image/wireless/health-check.sh"
HEALTH_SERVICE="$ROOT/tools/release-image/systemd/rpp-wireless-health.service"
HEALTH_TIMER="$ROOT/tools/release-image/systemd/rpp-wireless-health.timer"
OFFLINE_RECOVERY="$ROOT/tools/release-image/system/kiddos-offline-network-recovery.service"
BOOT_GUARD="$ROOT/tools/release-image/wireless/boot-guard.sh"
CONSUME_SCRIPT="$ROOT/tools/release-image/wireless/consume-overlay.sh"
SHUTDOWN="$ROOT/tools/release-image/wireless/clean-shutdown.sh"

"$ROOT/tools/release-image/tests/wifi-policy-test.sh"
grep -Fq 'After=connman.service local-fs.target' "$SERVICE"
grep -Fq 'ExecStart=/usr/libexec/kiddos-wifi-policy --apply' "$SERVICE"
grep -Fq 'TimeoutStartSec=20s' "$SERVICE"
! grep -Fq 'kiddos-wifi-policy.service' "$TARGET"
! grep -Fq 'rpp-wireless-health.timer' "$TARGET"
! grep -Fq 'multi-user.target' "$TARGET"
! grep -Eq 'Requires=.*(kiddos-wifi-policy|wireless-health)' "$TARGET"
! grep -Eq 'After=.*(kiddos-wifi-policy|wireless-health)' "$HOME"
grep -Fq 'RequiresMountsFor=/storage' "$SELECT"
grep -Fq 'Before=kernel-overlays.service' "$SELECT"
grep -Fq 'After=kernel-overlays.service systemd-modules-load.service systemd-udev-trigger.service storage.mount kiddos.target' "$CONSUME"
grep -Fq 'WantedBy=kiddos.target' "$CONSUME"
grep -Fq 'TimeoutStartSec=5s' "$CONSUME"
! grep -Fq 'rpp-wireless-consume.service' "$ROOT/tools/release-image/system/kiddos-hardware.service"
! grep -Fq 'unit_link(rootfs, "sysinit.target.wants", "rpp-wireless-consume.service")' "$ROOT/tools/release-image/build-owned-boot.py"
grep -Fq '"rpp-wireless-consume.service",' "$ROOT/tools/release-image/build-owned-boot.py"
grep -Fq 'wifi=disabled-by-parent' "$HEALTH"
grep -Fq 'wifi-not-restored-after-grace' "$HEALTH"
grep -Fq 'After=kiddos-runtime-integrity.service kernel-overlays.service systemd-modules-load.service connman.service' "$HEALTH_SERVICE"
grep -Fq 'After=kiddos-runtime-integrity.service' "$HEALTH_TIMER"
grep -Fq 'WantedBy=kiddos.target' "$OFFLINE_RECOVERY"
grep -Fq 'After=kiddos-runtime-integrity.service' "$OFFLINE_RECOVERY"
! grep -Fq 'multi-user.target' "$OFFLINE_RECOVERY"
grep -Fq 'kiddos-offline-network-recovery.service' "$ROOT/tools/release-image/build-owned-boot.py"
grep -Fq 'startWifiServicesAsync(' "$ROOT/device/working-ui/services/WifiService.hpp"
grep -Fq 'openWifiSettings(ui);' "$ROOT/device/working-ui/app/NavigationController.cpp"
grep -Fq 'startWifiServicesAsync(ui.wifi.serviceStartup)' \
    "$ROOT/device/working-ui/ui/UI.cpp"
grep -Fq 'wifiToggleAction(' "$ROOT/device/working-ui/ui/UI.cpp"
grep -Fq 'controller-raw event=joystick-button-down' \
    "$ROOT/device/working-ui/app/Application.cpp"
grep -Fq 'controller-input action=' "$ROOT/device/working-ui/app/NavigationController.cpp"
grep -Fq 'toggle-callback reached screen=wifi-settings' \
    "$ROOT/device/working-ui/app/NavigationController.cpp"
grep -Fq 'ui toggle callback action=' "$ROOT/device/working-ui/ui/UI.cpp"
grep -Fq 'service-start request stage=firewall' \
    "$ROOT/device/working-ui/services/WifiService.cpp"
grep -Fq ' child-exit stage=' \
    "$ROOT/device/working-ui/services/WifiService.cpp"
grep -Fq 'radio-command request command=' \
    "$ROOT/device/working-ui/services/WifiService.cpp"
grep -Fq 'wifi-control.log' \
    "$ROOT/device/working-ui/services/WifiService.cpp"
grep -Fq 'ui.wifi.session.compact(' \
    "$ROOT/device/working-ui/ui/SharedHeader.cpp"
grep -Fq 'ui.wifi.session.detail(' "$ROOT/device/working-ui/ui/UI.cpp"
! grep -Fq 'if (!ui.wifi.powerKnown)' "$ROOT/device/working-ui/ui/UI.cpp"
grep -Fq 'iptables.service' "$ROOT/device/working-ui/services/WifiService.cpp"
grep -Fq 'startWifiServicesAsync' "$ROOT/device/working-ui/tests/wifi_service_test.cpp"
grep -Fq 'WifiPagePhase::Uninitialized' \
    "$ROOT/device/working-ui/tests/wifi_service_test.cpp"
grep -Fq 'decision=unclean-fallback' "$BOOT_GUARD"
grep -Fq 'sync' "$BOOT_GUARD"
grep -Fq 'sync' "$HEALTH"
grep -Fq 'sync' "$SHUTDOWN"
! grep -Eq '(^|[;&[:space:]])sync([[:space:]]|$)' "$CONSUME_SCRIPT"

TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
STORAGE="$TEMP/storage"
STATE="$STORAGE/.config/rpp-wireless-persist"
SELECTOR="$STORAGE/.cache/kernel-overlays/rpp-wireless-persist.conf"
mkdir -p "$STATE/logs" "$STORAGE/.cache/kernel-overlays"
printf 'marker\n' > "$STATE/desired"
printf '%s\n' "$STATE/overlays/marker" > "$SELECTOR"
mkdir "$TEMP/bin"
cat > "$TEMP/bin/sync" <<'EOF'
#!/bin/sh
touch "$KIDDOS_TEST_SYNC_CALLED"
EOF
cat > "$TEMP/bin/kiddos-boot-diagnostics" <<'EOF'
#!/bin/sh
touch "$KIDDOS_TEST_DIAGNOSTICS_CALLED"
EOF
chmod +x "$TEMP/bin/sync"
chmod +x "$TEMP/bin/kiddos-boot-diagnostics"
KIDDOS_WIRELESS_STORAGE_ROOT="$STORAGE" \
KIDDOS_WIRELESS_BOOT_ID=consume-test-boot \
KIDDOS_WIRELESS_KERNEL_RELEASE=4.4.189 \
KIDDOS_TEST_SYNC_CALLED="$TEMP/sync-called" \
KIDDOS_TEST_DIAGNOSTICS_CALLED="$TEMP/diagnostics-called" \
PATH="$TEMP/bin:$PATH" sh "$CONSUME_SCRIPT"
[[ ! -e "$TEMP/sync-called" ]]
[[ ! -e "$TEMP/diagnostics-called" ]]
[[ ! -e "$SELECTOR" ]]
[[ -f "$STATE/consumed/consume-test-boot.conf" ]]

printf 'PASS: wireless recovery markers remain synced; selector consumption is atomic, bounded, and does not run global sync\n'
