#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
script="$root/device/working-ui/deploy-kiddos-runtime-blue.sh"
grep -Fq 'ui_target=/storage/roms/.kiddos/kiddos-ui' "$script"
grep -Fq 'hardware_target=/storage/roms/.kiddos/retropixel-server' "$script"
grep -Fq 'badge_target=/storage/roms/.kiddos-ui-assets/kiddos-home-badge.png' "$script"
grep -Fq 'bezel_target=/storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png' "$script"
grep -Fq 'platform_icons_target=/storage/roms/.kiddos-ui-assets/platform-icons.png' "$script"
grep -Fq 'update_root=/storage/roms/.kiddos-runtime-updates' "$script"
grep -Fq 'active_manifest=/storage/.config/kiddos/runtime-overrides.json' "$script"
grep -Fq 'ui_backup="$ui_target.pre-ui-update-$deploy_id"' "$script"
grep -Fq 'badge_backup="$badge_target.pre-ui-update-$deploy_id"' "$script"
grep -Fq 'bezel_backup="$bezel_target.pre-ui-update-$deploy_id"' "$script"
grep -Fq 'cp -p "$BEZEL_BACKUP" "$BEZEL.restore-$ID"' "$script"
grep -Fq 'sha256sum "$BEZEL"); [ "$1" = "$BEZEL_BEFORE" ]' "$script"
grep -Fq 'platform_icons_backup="$platform_icons_target.pre-ui-update-$deploy_id"' "$script"
grep -Fq 'RUNTIME_UPDATE_PROTOCOL = "authorized-runtime-updates-v1"' "$script"
grep -Fq -- '--validate-update "$CANDIDATE"' "$script"
grep -Fq -- '--activate-update "$CANDIDATE"' "$script"
grep -Fq -- '--rollback-update' "$script"
grep -Fq 'mv "$STAGE" "$GENERATION"' "$script"
grep -Fq 'cp -p "$source" "$destination"' "$script"
grep -Fq 'stage_reuse_file=' "$script"
grep -Fq 'ssh_device sh -s -- "$stage_dir" /storage/roms/.kiddos-ui-assets' "$script"
grep -Fq 'done < "$STAGE/.stage-reuse-list"' "$script"
grep -Fq 'gzip -1 -c "$binary"' "$script"
grep -Fq 'gzip -dc >' "$script"
grep -Fq 'systemctl restart kiddos-runtime-integrity.service' "$script"
grep -Fq 'pgrep -x retroarch' "$script"
grep -Fq 'INSTALLED_UI_SHA256=' "$script"
grep -Fq 'PRESERVED_HARDWARE_SHA256=' "$script"
grep -Fq 'INSTALLED_BADGE_SHA256=' "$script"
grep -Fq 'INSTALLED_BEZEL_SHA256=' "$script"
grep -Fq 'INSTALLED_PLATFORM_ICONS_SHA256=' "$script"
grep -Fq 'ROLLBACK_PLATFORM_ICONS=' "$script"
grep -Fq 'mountpoint -q /storage' "$script"
grep -Fq 'connman.service' "$script"
if grep -Eq '"\.kiddos/retropixel-server"|cat > .*retropixel-server|systemctl restart kiddos-hardware' "$script"; then
    echo "FAIL: update attempts to modify the immutable hardware-service component" >&2
    exit 1
fi
if grep -Eq '/storage/\.config/retroarch|/storage/\.config/kiddos/(mpv-input|slots|experience|wifi-enabled|audio|brightness|home-timezone)' "$script"; then
    echo "FAIL: Home header deployment references unrelated device configuration" >&2
    exit 1
fi
bash -n "$script"
bash -n "$root/device/working-ui/deploy-kiddos-home-header-blue.sh"

remote_body="$(mktemp)"
python3 - "$script" "$remote_body" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
start_marker = "<<'REMOTE_INSTALL'\n"
end_marker = "\nREMOTE_INSTALL\n"
start = source.index(start_marker) + len(start_marker)
end = source.index(end_marker, start)
Path(sys.argv[2]).write_text(source[start:end], encoding="utf-8")
preflight_marker = "<<'REMOTE_PREFLIGHT'\n"
preflight_start = source.index(preflight_marker) + len(preflight_marker)
preflight_end = source.index("\nREMOTE_PREFLIGHT\n", preflight_start)
Path(sys.argv[2] + ".preflight").write_text(
    source[preflight_start:preflight_end], encoding="utf-8")
PY
sh -n "$remote_body"
sh -n "$remote_body.preflight"
if grep -Fq 'set --' "$remote_body.preflight"; then
    echo "deployment preflight must preserve its positional theme path list" >&2
    exit 1
fi
rm -f "$remote_body" "$remote_body.preflight"

set +e
env -u KIDDOS_DEVICE bash "$root/device/working-ui/deploy-kiddos-home-header-blue.sh" >/tmp/kiddos-home-header-deploy-no-target.out 2>&1
status=$?
set -e
[[ "$status" -eq 2 ]]
grep -Fq 'Set KIDDOS_DEVICE=kiddos-blue' /tmp/kiddos-home-header-deploy-no-target.out
rm -f /tmp/kiddos-home-header-deploy-no-target.out
echo "PASS: persistent deployment stages UI assets through the installed whitelist and verifies the unchanged hardware service"
