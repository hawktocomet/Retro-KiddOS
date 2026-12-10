#!/usr/bin/env bash
set -euo pipefail

remote="${KIDDOS_DEVICE:-}"
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$script_dir/../.." && pwd)"
binary="${KIDDOS_UI_BINARY:-$project_root/../Build-Workspace/build/arm64/kiddos-ui}"
badge="$script_dir/assets/branding/kiddos-home-badge.png"
bezel="$script_dir/assets/bezels/kiddos-minimal-bezel.png"
[[ -n "$remote" ]] || { echo "Set KIDDOS_DEVICE=kiddos-blue." >&2; exit 2; }
[[ -x "$binary" ]] && file "$binary" | grep -q 'ELF 64-bit LSB.*ARM aarch64' || {
    echo "Expected an executable ARM64 UI binary: $binary" >&2; exit 2;
}
[[ -f "$badge" && -f "$bezel" ]] || {
    echo "A required KiddOS runtime asset is missing." >&2; exit 2;
}

work="$(mktemp -d)"
control_path="${KIDDOS_SSH_CONTROL_PATH:-$work/ssh-%C}"
ssh_options=(-o ControlMaster=auto -o ControlPersist=90 -o "ControlPath=$control_path" -o ConnectTimeout=10)
cleanup() {
    if [[ -z "${KIDDOS_SSH_CONTROL_PATH:-}" ]]; then
        ssh "${ssh_options[@]}" -O exit "$remote" >/dev/null 2>&1 || true
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT
ssh_device() { ssh "${ssh_options[@]}" "$remote" "$@"; }

deploy_id="$(date +%Y%m%d-%H%M%S)-$$"
ui_target=/storage/roms/.kiddos/kiddos-ui
hardware_target=/storage/roms/.kiddos/retropixel-server
badge_target=/storage/roms/.kiddos-ui-assets/kiddos-home-badge.png
bezel_target=/storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png
update_root=/storage/roms/.kiddos-runtime-updates
stage_dir="$update_root/.staging-$deploy_id"
generation_dir="$update_root/$deploy_id"
active_manifest=/storage/.config/kiddos/runtime-overrides.json
candidate_manifest="$active_manifest.new-$deploy_id"
ui_backup="$ui_target.pre-ui-update-$deploy_id"
badge_backup="$badge_target.pre-ui-update-$deploy_id"
bezel_backup="$bezel_target.pre-ui-update-$deploy_id"

ui_expected="$(sha256sum "$binary" | cut -d ' ' -f 1)"
badge_expected="$(sha256sum "$badge" | cut -d ' ' -f 1)"
bezel_expected="$(sha256sum "$bezel" | cut -d ' ' -f 1)"
ui_bytes="$(stat -c '%s' "$binary")"
badge_bytes="$(stat -c '%s' "$badge")"
bezel_bytes="$(stat -c '%s' "$bezel")"
candidate_local="$work/runtime-overrides.json.new-$deploy_id"

python3 - "$candidate_local" "$deploy_id" "$binary" "$badge" "$bezel" <<'PY'
import hashlib
import json
from pathlib import Path
import sys

output = Path(sys.argv[1])
generation = sys.argv[2]
files = [
    (".kiddos/kiddos-ui", Path(sys.argv[3]), 0o755),
    (".kiddos-ui-assets/kiddos-home-badge.png", Path(sys.argv[4]), 0o644),
    (".kiddos-ui-assets/kiddos-minimal-bezel.png", Path(sys.argv[5]), 0o644),
]
entries = []
for relative, source, mode in files:
    data = source.read_bytes()
    entries.append({
        "path": relative,
        "sha256": hashlib.sha256(data).hexdigest(),
        "size": len(data),
        "mode": mode,
    })
output.write_text(json.dumps({
    "version": 1,
    "generation": generation,
    "files": entries,
}, sort_keys=True, separators=(",", ":")) + "\n", encoding="utf-8")
output.chmod(0o600)
PY

echo "===== BLUE PERSISTENT UI DEPLOYMENT PREFLIGHT ====="
echo "Device: $remote"
echo "Generation: $generation_dir"
echo "UI SHA-256: $ui_expected"
echo "Badge SHA-256: $badge_expected"
echo "Gameplay bezel SHA-256: $bezel_expected"
echo "Current hardware service will be preserved; the installed integrity policy does not authorize replacing it."
echo "UI rollback snapshot: $ui_backup"

baseline="$(ssh_device sh -s <<'REMOTE_PREFLIGHT'
set -eu
UI=/storage/roms/.kiddos/kiddos-ui
HARDWARE=/storage/roms/.kiddos/retropixel-server
BADGE=/storage/roms/.kiddos-ui-assets/kiddos-home-badge.png
BEZEL=/storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png
INTEGRITY=/usr/libexec/kiddos-runtime-integrity
[ -x "$UI" ] && [ -x "$HARDWARE" ] && [ -x "$INTEGRITY" ] || { echo 'ERROR=KiddOS runtime or integrity verifier missing' >&2; exit 1; }
mountpoint -q /storage && mountpoint -q /storage/roms || { echo 'ERROR=storage mount missing' >&2; exit 1; }
grep -Fq 'RUNTIME_UPDATE_PROTOCOL = "authorized-runtime-updates-v1"' "$INTEGRITY" || { echo 'ERROR=installed runtime update protocol missing' >&2; exit 3; }
FEATURES=$("$INTEGRITY" --features) || { echo 'ERROR=integrity feature query failed' >&2; exit 3; }
[ "$FEATURES" = authorized-runtime-updates-v1 ] || { echo 'ERROR=incompatible runtime update protocol' >&2; exit 3; }
systemctl is-active --quiet kiddos-runtime-integrity.service || { echo 'ERROR=integrity service inactive' >&2; exit 1; }
systemctl is-active --quiet kiddos-home.service || { echo 'ERROR=KiddOS Home inactive' >&2; exit 1; }
systemctl is-active --quiet kiddos-hardware.service || { echo 'ERROR=hardware service inactive' >&2; exit 1; }
systemctl is-active --quiet connman.service || { echo 'ERROR=ConnMan inactive' >&2; exit 1; }
systemctl is-active --quiet sshd.service || { echo 'ERROR=SSH inactive' >&2; exit 1; }
set -- $(sha256sum "$UI"); printf 'UI_SHA256=%s\n' "$1"
set -- $(sha256sum "$HARDWARE"); printf 'HARDWARE_SHA256=%s\n' "$1"
if [ -f "$BADGE" ]; then set -- $(sha256sum "$BADGE"); printf 'BADGE_SHA256=%s\n' "$1"; else printf 'BADGE_SHA256=MISSING\n'; fi
if [ -f "$BEZEL" ]; then set -- $(sha256sum "$BEZEL"); printf 'BEZEL_SHA256=%s\n' "$1"; else printf 'BEZEL_SHA256=MISSING\n'; fi
if [ -f /storage/.config/kiddos/runtime-overrides.json ]; then set -- $(sha256sum /storage/.config/kiddos/runtime-overrides.json); printf 'OVERRIDES_SHA256=%s\n' "$1"; else printf 'OVERRIDES_SHA256=MISSING\n'; fi
printf 'GAMES_AVAILABLE_KB=%s\n' "$(df -Pk /storage/roms | awk 'NR == 2 {print $4}')"
REMOTE_PREFLIGHT
)"
printf '%s\n' "$baseline"

ui_before="$(sed -n 's/^UI_SHA256=//p' <<< "$baseline")"
hardware_before="$(sed -n 's/^HARDWARE_SHA256=//p' <<< "$baseline")"
badge_before="$(sed -n 's/^BADGE_SHA256=//p' <<< "$baseline")"
bezel_before="$(sed -n 's/^BEZEL_SHA256=//p' <<< "$baseline")"
overrides_before="$(sed -n 's/^OVERRIDES_SHA256=//p' <<< "$baseline")"
available_kb="$(sed -n 's/^GAMES_AVAILABLE_KB=//p' <<< "$baseline")"
[[ "$ui_before" =~ ^[0-9a-f]{64}$ && "$hardware_before" =~ ^[0-9a-f]{64}$ &&
   ( "$badge_before" == MISSING || "$badge_before" =~ ^[0-9a-f]{64}$ ) &&
   ( "$bezel_before" == MISSING || "$bezel_before" =~ ^[0-9a-f]{64}$ ) &&
   ( "$overrides_before" == MISSING || "$overrides_before" =~ ^[0-9a-f]{64}$ ) &&
   "$available_kb" =~ ^[0-9]+$ ]] || { echo "Invalid device baseline." >&2; exit 1; }
(( available_kb * 1024 >= 2 * (ui_bytes + badge_bytes + bezel_bytes) )) || {
    echo "Insufficient GAMES space for staged generation and rollback." >&2; exit 1;
}

ssh_device sh -s -- "$stage_dir" "$candidate_manifest" <<'REMOTE_STAGE'
set -eu
STAGE=$1; CANDIDATE=$2
umask 077
mkdir -p "$STAGE/.kiddos" "$STAGE/.kiddos-ui-assets" "${CANDIDATE%/*}"
: > "$CANDIDATE"
REMOTE_STAGE

ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$stage_dir/.kiddos/kiddos-ui'" < "$binary"
ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$stage_dir/.kiddos-ui-assets/kiddos-home-badge.png'" < "$badge"
ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$stage_dir/.kiddos-ui-assets/kiddos-minimal-bezel.png'" < "$bezel"
ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$candidate_manifest'" < "$candidate_local"

ssh_device sh -s -- \
    "$deploy_id" "$stage_dir" "$generation_dir" "$candidate_manifest" \
    "$ui_target" "$badge_target" "$bezel_target" \
    "$ui_backup" "$badge_backup" "$bezel_backup" \
    "$ui_expected" "$badge_expected" "$bezel_expected" \
    "$ui_before" "$badge_before" "$bezel_before" "$hardware_before" "$overrides_before" \
    <<'REMOTE_INSTALL'
set -eu
ID=$1; STAGE=$2; GENERATION=$3; CANDIDATE=$4
UI=$5; BADGE=$6; BEZEL=$7
UI_BACKUP=$8; BADGE_BACKUP=$9; BEZEL_BACKUP=${10}
UI_EXPECTED=${11}; BADGE_EXPECTED=${12}; BEZEL_EXPECTED=${13}
UI_BEFORE=${14}; BADGE_BEFORE=${15}; BEZEL_BEFORE=${16}; HARDWARE_BEFORE=${17}; OVERRIDES_BEFORE=${18}
HARDWARE=/storage/roms/.kiddos/retropixel-server
UPDATE_ROOT=/storage/roms/.kiddos-runtime-updates
ACTIVE=/storage/.config/kiddos/runtime-overrides.json
UPDATE_BACKUP="$ACTIVE.rollback-$ID"
if [ "$OVERRIDES_BEFORE" = MISSING ]; then UPDATE_BACKUP_STATE=ABSENT
else UPDATE_BACKUP_STATE="$UPDATE_BACKUP"; fi
ACTIVATION_ATTEMPTED=0
BEZEL_BACKUP_STATE=MISSING

fail() { echo "ERROR=$*" >&2; exit 1; }
rollback() {
    echo 'Attempting transactional UI deployment rollback.' >&2
    failed=0
    if [ "$ACTIVATION_ATTEMPTED" = 1 ]; then
        if [ "$UPDATE_BACKUP_STATE" = ABSENT ]; then
            /usr/libexec/kiddos-runtime-integrity --rollback-update ABSENT || failed=1
        elif [ -f "$UPDATE_BACKUP" ]; then
            /usr/libexec/kiddos-runtime-integrity --rollback-update "$UPDATE_BACKUP" || failed=1
        else failed=1; fi
        systemctl restart kiddos-runtime-integrity.service || failed=1
    fi
    if [ "$BEZEL_BACKUP_STATE" = MISSING ]; then
        rm -f "$BEZEL" || failed=1
    elif [ -f "$BEZEL_BACKUP" ]; then
        cp -p "$BEZEL_BACKUP" "$BEZEL.restore-$ID" && mv -f "$BEZEL.restore-$ID" "$BEZEL" || failed=1
    fi
    if [ "$BADGE_BEFORE" = MISSING ]; then rm -f "$BADGE" || failed=1
    elif [ -f "$BADGE_BACKUP" ]; then cp -p "$BADGE_BACKUP" "$BADGE.restore-$ID" && mv -f "$BADGE.restore-$ID" "$BADGE" || failed=1
    else failed=1; fi
    if [ -f "$UI_BACKUP" ]; then cp -p "$UI_BACKUP" "$UI.restore-$ID" && mv -f "$UI.restore-$ID" "$UI" || failed=1; fi
    sync
    systemctl restart kiddos-home.service || failed=1
    sleep 4
    systemctl is-active --quiet kiddos-home.service || failed=1
    set -- $(sha256sum "$UI"); [ "$1" = "$UI_BEFORE" ] || failed=1
    if [ "$BADGE_BEFORE" = MISSING ]; then [ ! -e "$BADGE" ] || failed=1
    else set -- $(sha256sum "$BADGE"); [ "$1" = "$BADGE_BEFORE" ] || failed=1; fi
    if [ "$BEZEL_BEFORE" = MISSING ]; then [ ! -e "$BEZEL" ] || failed=1
    else set -- $(sha256sum "$BEZEL"); [ "$1" = "$BEZEL_BEFORE" ] || failed=1; fi
    set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || failed=1
    [ "$failed" -eq 0 ] && echo 'ROLLBACK=verified' || echo 'ROLLBACK=FAILED' >&2
    return "$failed"
}

INTEGRITY=/usr/libexec/kiddos-runtime-integrity
FEATURES=$("$INTEGRITY" --features) || fail 'installed verifier feature query failed'
[ "$FEATURES" = authorized-runtime-updates-v1 ] || fail 'installed verifier protocol changed'
[ -f "$STAGE/.kiddos/kiddos-ui" ] && [ -f "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png" ] && [ -f "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png" ] || fail 'incomplete UI generation'
set -- $(sha256sum "$STAGE/.kiddos/kiddos-ui"); [ "$1" = "$UI_EXPECTED" ] || fail 'staged UI checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png"); [ "$1" = "$BADGE_EXPECTED" ] || fail 'staged badge checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png"); [ "$1" = "$BEZEL_EXPECTED" ] || fail 'staged bezel checksum mismatch'
set -- $(sha256sum "$UI"); [ "$1" = "$UI_BEFORE" ] || fail 'installed UI changed after preflight'
set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || fail 'hardware service changed after preflight'
if [ "$BADGE_BEFORE" = MISSING ]; then [ ! -e "$BADGE" ] || fail 'badge changed after preflight'; else set -- $(sha256sum "$BADGE"); [ "$1" = "$BADGE_BEFORE" ] || fail 'badge changed after preflight'; fi
if [ "$BEZEL_BEFORE" = MISSING ]; then [ ! -e "$BEZEL" ] || fail 'bezel changed after preflight'; else set -- $(sha256sum "$BEZEL"); [ "$1" = "$BEZEL_BEFORE" ] || fail 'bezel changed after preflight'; fi
if [ "$OVERRIDES_BEFORE" = MISSING ]; then [ ! -e "$ACTIVE" ] || fail 'update manifest changed after preflight'; else set -- $(sha256sum "$ACTIVE"); [ "$1" = "$OVERRIDES_BEFORE" ] || fail 'update manifest changed after preflight'; fi
[ ! -e "$UI_BACKUP" ] && [ ! -e "$BADGE_BACKUP" ] && [ ! -e "$BEZEL_BACKUP" ] && [ ! -e "$GENERATION" ] || fail 'deployment checkpoint path already exists'
cp -p "$UI" "$UI_BACKUP" || fail 'could not preserve UI rollback copy'
if [ "$BADGE_BEFORE" != MISSING ]; then cp -p "$BADGE" "$BADGE_BACKUP" || fail 'could not preserve badge rollback copy'; fi
if [ "$BEZEL_BEFORE" != MISSING ]; then cp -p "$BEZEL" "$BEZEL_BACKUP" || fail 'could not preserve bezel rollback copy'; fi
BEZEL_BACKUP_STATE=$BEZEL_BEFORE
set -- $(sha256sum "$UI_BACKUP"); [ "$1" = "$UI_BEFORE" ] || fail 'UI rollback checksum mismatch'
if [ "$BADGE_BEFORE" != MISSING ]; then set -- $(sha256sum "$BADGE_BACKUP"); [ "$1" = "$BADGE_BEFORE" ] || fail 'badge rollback checksum mismatch'; fi
chmod 755 "$STAGE/.kiddos/kiddos-ui"
chmod 644 "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png" "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png"
chmod 600 "$CANDIDATE"
sync
mv "$STAGE" "$GENERATION" || fail 'could not finish runtime generation staging'
sync
"$INTEGRITY" --validate-update "$CANDIDATE" || fail 'integrity verifier rejected UI generation'

ACTIVATION_ATTEMPTED=1
if output=$("$INTEGRITY" --activate-update "$CANDIDATE"); then
    printf '%s\n' "$output"
    activation_backup=$(printf '%s\n' "$output" | sed -n 's/^ACTIVE_UPDATE_BACKUP=//p')
    [ -z "$activation_backup" ] || UPDATE_BACKUP_STATE=$activation_backup
else
    rollback || echo 'CRITICAL=deployment rollback failed' >&2
    fail 'could not atomically activate UI update'
fi

if ! systemctl restart kiddos-runtime-integrity.service; then rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'integrity verification or repair failed'; fi
set -- $(sha256sum "$UI"); [ "$1" = "$UI_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed UI checksum mismatch'; }
set -- $(sha256sum "$BADGE"); [ "$1" = "$BADGE_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed badge checksum mismatch'; }
set -- $(sha256sum "$BEZEL"); [ "$1" = "$BEZEL_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed bezel checksum mismatch'; }
if ! systemctl restart kiddos-home.service; then rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'KiddOS Home failed to restart'; fi
sleep 4
systemctl is-active --quiet kiddos-home.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'KiddOS Home did not stay active'; }
systemctl is-active --quiet kiddos-runtime-integrity.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'integrity service inactive'; }
systemctl is-active --quiet kiddos-hardware.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'hardware service inactive'; }
systemctl is-active --quiet connman.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'ConnMan inactive'; }
systemctl is-active --quiet sshd.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'SSH inactive'; }
mountpoint -q /storage && mountpoint -q /storage/roms || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'storage mounts unhealthy'; }
set -- $(sha256sum "$UI"); echo "INSTALLED_UI_SHA256=$1"
set -- $(sha256sum "$BADGE"); echo "INSTALLED_BADGE_SHA256=$1"
set -- $(sha256sum "$BEZEL"); echo "INSTALLED_BEZEL_SHA256=$1"
set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'preserved hardware service checksum changed'; }; echo "PRESERVED_HARDWARE_SHA256=$1"
set -- $(sha256sum "$ACTIVE"); echo "ACTIVE_UPDATE_MANIFEST_SHA256=$1"
echo "ROLLBACK_UI=$UI_BACKUP"
echo "ROLLBACK_BADGE=$BADGE_BACKUP"
echo "ROLLBACK_BEZEL=$([ "$BEZEL_BEFORE" = MISSING ] && echo ABSENT || echo "$BEZEL_BACKUP")"
echo "ROLLBACK_UPDATE_MANIFEST=$UPDATE_BACKUP_STATE"
echo 'SERVICES=home,integrity,hardware,connman,ssh active'
echo 'STORAGE=mounted'
df -h /storage /storage/roms
REMOTE_INSTALL

echo "Blue persistent UI deployment succeeded with active runtime generation $generation_dir."
