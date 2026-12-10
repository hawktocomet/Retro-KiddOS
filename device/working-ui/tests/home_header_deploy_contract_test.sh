#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
script="$root/device/working-ui/deploy-kiddos-home-header-blue.sh"
grep -Fq 'ui_target=/storage/roms/.kiddos/kiddos-ui' "$script"
grep -Fq 'hardware_target=/storage/roms/.kiddos/retropixel-server' "$script"
grep -Fq 'badge_target=/storage/roms/.kiddos-ui-assets/kiddos-home-badge.png' "$script"
grep -Fq 'bezel_target=/storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png' "$script"
grep -Fq 'timezone_target=/storage/.config/kiddos/home-timezone.conf' "$script"
grep -Fq 'timezone_stage="$timezone_target.stage-$deploy_id"' "$script"
grep -Fq 'update_root=/storage/roms/.kiddos-runtime-updates' "$script"
grep -Fq 'active_manifest=/storage/.config/kiddos/runtime-overrides.json' "$script"
grep -Fq 'ui_backup="$ui_target.pre-home-header-$deploy_id"' "$script"
grep -Fq 'hardware_backup="$hardware_target.pre-controls-$deploy_id"' "$script"
grep -Fq '".kiddos/retropixel-server"' "$script"
grep -Fq 'badge_backup="$badge_target.pre-home-header-$deploy_id"' "$script"
grep -Fq 'bezel_backup="$bezel_target.pre-game-display-$deploy_id"' "$script"
grep -Fq 'timezone_backup="$timezone_target.pre-home-header-$deploy_id"' "$script"
grep -Fq 'RUNTIME_UPDATE_PROTOCOL = "authorized-runtime-updates-v1"' "$script"
grep -Fq -- '--validate-update "$CANDIDATE"' "$script"
grep -Fq -- '--activate-update "$CANDIDATE"' "$script"
grep -Fq -- '--rollback-update' "$script"
grep -Fq 'mv "$STAGE" "$GENERATION"' "$script"
grep -Fq 'TIMEZONE_STAGE="$TIMEZONE.stage-$ID"' "$script"
grep -Fq 'timezone_tmp="$TIMEZONE.new-$ID"' "$script"
grep -Fq 'cp "$TIMEZONE_STAGE" "$timezone_tmp"' "$script"
grep -Fq 'mv -f "$timezone_tmp" "$TIMEZONE"' "$script"
grep -Fq 'systemctl restart kiddos-runtime-integrity.service' "$script"
grep -Fq 'INSTALLED_UI_SHA256=' "$script"
grep -Fq 'INSTALLED_HARDWARE_SHA256=' "$script"
grep -Fq 'INSTALLED_BADGE_SHA256=' "$script"
grep -Fq 'INSTALLED_BEZEL_SHA256=' "$script"
grep -Fq 'INSTALLED_TIMEZONE_SHA256=' "$script"
grep -Fq 'mountpoint -q /storage' "$script"
grep -Fq 'connman.service' "$script"
if grep -Eq '/storage/\.config/retroarch|/storage/\.config/kiddos/(mpv-input|slots|experience|wifi-enabled|audio|brightness)' "$script"; then
    echo "FAIL: Home header deployment references unrelated device configuration" >&2
    exit 1
fi
bash -n "$script"

remote_body="$(mktemp)"
python3 - "$script" "$remote_body" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
start_marker = "<<'REMOTE_INSTALL'\n"
end_marker = "\nREMOTE_INSTALL\nthen"
start = source.index(start_marker) + len(start_marker)
end = source.index(end_marker, start)
Path(sys.argv[2]).write_text(source[start:end], encoding="utf-8")
PY
sh -n "$remote_body"
rm -f "$remote_body"

set +e
env -u KIDDOS_DEVICE bash "$script" >/tmp/kiddos-home-header-deploy-no-target.out 2>&1
status=$?
set -e
[[ "$status" -eq 2 ]]
grep -Fq 'Set KIDDOS_DEVICE=kiddos-blue' /tmp/kiddos-home-header-deploy-no-target.out
rm -f /tmp/kiddos-home-header-deploy-no-target.out
echo "PASS: persistent deployment stages UI, hardware and assets with manifest and component rollback"
