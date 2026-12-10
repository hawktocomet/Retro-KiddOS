#!/usr/bin/env bash
set -euo pipefail

remote="${KIDDOS_DEVICE:-}"
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$script_dir/../.." && pwd)"
binary="${KIDDOS_UI_BINARY:-$project_root/../Build-Workspace/build/arm64/kiddos-ui}"
hardware_binary="${KIDDOS_HARDWARE_BINARY:-$project_root/../Build-Workspace/build/arm64/kiddos-hardware-service/retropixel-server}"
badge="$script_dir/assets/branding/kiddos-home-badge.png"
bezel="$script_dir/assets/bezels/kiddos-minimal-bezel.png"
timezone="$script_dir/defaults/home-timezone.conf"
[[ -n "$remote" ]] || { echo "Set KIDDOS_DEVICE=kiddos-blue." >&2; exit 2; }
[[ -x "$binary" ]] && file "$binary" | grep -q 'ELF 64-bit LSB.*ARM aarch64' || {
    echo "Expected an executable ARM64 UI binary: $binary" >&2; exit 2;
}
[[ -x "$hardware_binary" ]] && file "$hardware_binary" | grep -q 'ELF 64-bit LSB.*ARM aarch64' || {
    echo "Expected an executable ARM64 hardware-service binary: $hardware_binary" >&2; exit 2;
}
[[ -f "$badge" && -f "$bezel" && -f "$timezone" ]] || {
    echo "A required KiddOS UI asset or timezone setting is missing." >&2; exit 2;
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
timezone_target=/storage/.config/kiddos/home-timezone.conf
timezone_stage="$timezone_target.stage-$deploy_id"
update_root=/storage/roms/.kiddos-runtime-updates
stage_dir="$update_root/.staging-$deploy_id"
generation_dir="$update_root/$deploy_id"
active_manifest=/storage/.config/kiddos/runtime-overrides.json
candidate_manifest="$active_manifest.new-$deploy_id"
ui_backup="$ui_target.pre-home-header-$deploy_id"
hardware_backup="$hardware_target.pre-controls-$deploy_id"
badge_backup="$badge_target.pre-home-header-$deploy_id"
bezel_backup="$bezel_target.pre-game-display-$deploy_id"
timezone_backup="$timezone_target.pre-home-header-$deploy_id"

ui_expected="$(sha256sum "$binary" | cut -d ' ' -f 1)"
hardware_expected="$(sha256sum "$hardware_binary" | cut -d ' ' -f 1)"
badge_expected="$(sha256sum "$badge" | cut -d ' ' -f 1)"
bezel_expected="$(sha256sum "$bezel" | cut -d ' ' -f 1)"
timezone_expected="$(sha256sum "$timezone" | cut -d ' ' -f 1)"
ui_bytes="$(stat -c '%s' "$binary")"
hardware_bytes="$(stat -c '%s' "$hardware_binary")"
badge_bytes="$(stat -c '%s' "$badge")"
bezel_bytes="$(stat -c '%s' "$bezel")"
timezone_bytes="$(stat -c '%s' "$timezone")"
candidate_local="$work/runtime-overrides.json.new-$deploy_id"

python3 - "$candidate_local" "$deploy_id" "$binary" "$badge" "$hardware_binary" "$bezel" <<'PY'
import hashlib
import json
from pathlib import Path
import sys

output = Path(sys.argv[1])
generation = sys.argv[2]
files = [
    (".kiddos/kiddos-ui", Path(sys.argv[3]), 0o755),
    (".kiddos-ui-assets/kiddos-home-badge.png", Path(sys.argv[4]), 0o644),
    (".kiddos/retropixel-server", Path(sys.argv[5]), 0o755),
    (".kiddos-ui-assets/kiddos-minimal-bezel.png", Path(sys.argv[6]), 0o644),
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

echo "===== BLUE HOME HEADER DEPLOYMENT PREFLIGHT ====="
echo "Device: $remote"
echo "Persistent generation: $generation_dir"
echo "UI SHA-256: $ui_expected"
echo "Hardware service SHA-256: $hardware_expected"
echo "Badge SHA-256: $badge_expected"
echo "Gameplay bezel SHA-256: $bezel_expected"
echo "Household timezone SHA-256: $timezone_expected"
echo "Executable rollback snapshot: $ui_backup"
echo "Hardware rollback snapshot: $hardware_backup"
echo "Badge rollback snapshot: $badge_backup or previous state ABSENT"
echo "Gameplay bezel rollback snapshot: $bezel_backup or previous state ABSENT"
echo "Timezone rollback snapshot: $timezone_backup or previous state ABSENT"

baseline="$(ssh_device sh -s <<'REMOTE_PREFLIGHT'
set -eu
UI=/storage/roms/.kiddos/kiddos-ui
HARDWARE=/storage/roms/.kiddos/retropixel-server
BADGE=/storage/roms/.kiddos-ui-assets/kiddos-home-badge.png
BEZEL=/storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png
TIMEZONE=/storage/.config/kiddos/home-timezone.conf
INTEGRITY=/usr/libexec/kiddos-runtime-integrity
[ -x "$UI" ] && [ -x "$HARDWARE" ] && [ -x "$INTEGRITY" ] || { echo 'ERROR=KiddOS runtime or integrity verifier missing' >&2; exit 1; }
mountpoint -q /storage && mountpoint -q /storage/roms || { echo 'ERROR=storage mount missing' >&2; exit 1; }
grep -Fq 'RUNTIME_UPDATE_PROTOCOL = "authorized-runtime-updates-v1"' "$INTEGRITY" || {
    echo 'ERROR=installed SYSTEM integrity verifier lacks persistent update protocol; no device files changed' >&2
    exit 3
}
FEATURES=$("$INTEGRITY" --features) || {
    echo 'ERROR=installed SYSTEM could not report runtime update features' >&2
    exit 3
}
[ "$FEATURES" = authorized-runtime-updates-v1 ] || {
    echo 'ERROR=installed SYSTEM runtime update protocol is incompatible; no device files changed' >&2
    exit 3
}
[ -d /storage/.config/kiddos ] || { echo 'ERROR=KiddOS STORAGE configuration directory missing' >&2; exit 1; }
systemctl is-active --quiet kiddos-runtime-integrity.service || { echo 'ERROR=runtime integrity service inactive' >&2; exit 1; }
systemctl is-active --quiet kiddos-home.service || { echo 'ERROR=KiddOS Home inactive' >&2; exit 1; }
systemctl is-active --quiet kiddos-hardware.service || { echo 'ERROR=hardware service inactive' >&2; exit 1; }
systemctl is-active --quiet connman.service || { echo 'ERROR=ConnMan inactive' >&2; exit 1; }
systemctl is-active --quiet sshd.service || { echo 'ERROR=SSH inactive' >&2; exit 1; }
set -- $(sha256sum "$UI"); printf 'UI_SHA256=%s\n' "$1"
set -- $(sha256sum "$HARDWARE"); printf 'HARDWARE_SHA256=%s\n' "$1"
if [ -f "$BADGE" ]; then set -- $(sha256sum "$BADGE"); printf 'BADGE_SHA256=%s\n' "$1"; else printf 'BADGE_SHA256=MISSING\n'; fi
if [ -f "$BEZEL" ]; then set -- $(sha256sum "$BEZEL"); printf 'BEZEL_SHA256=%s\n' "$1"; else printf 'BEZEL_SHA256=MISSING\n'; fi
if [ -f "$TIMEZONE" ]; then set -- $(sha256sum "$TIMEZONE"); printf 'TIMEZONE_SHA256=%s\n' "$1"; else printf 'TIMEZONE_SHA256=MISSING\n'; fi
if [ -f /storage/.config/kiddos/runtime-overrides.json ]; then
    set -- $(sha256sum /storage/.config/kiddos/runtime-overrides.json); printf 'OVERRIDES_SHA256=%s\n' "$1"
else printf 'OVERRIDES_SHA256=MISSING\n'; fi
printf 'GAMES_AVAILABLE_KB=%s\n' "$(df -Pk /storage/roms | awk 'NR == 2 {print $4}')"
printf 'STORAGE_AVAILABLE_KB=%s\n' "$(df -Pk /storage | awk 'NR == 2 {print $4}')"
printf 'JOURNAL_STORAGE=%s\n' "$(systemctl is-active kiddos-journal-storage.service 2>/dev/null || true)"
REMOTE_PREFLIGHT
)"
printf '%s\n' "$baseline"

ui_baseline="$(sed -n 's/^UI_SHA256=//p' <<< "$baseline")"
hardware_baseline="$(sed -n 's/^HARDWARE_SHA256=//p' <<< "$baseline")"
badge_baseline="$(sed -n 's/^BADGE_SHA256=//p' <<< "$baseline")"
bezel_baseline="$(sed -n 's/^BEZEL_SHA256=//p' <<< "$baseline")"
timezone_baseline="$(sed -n 's/^TIMEZONE_SHA256=//p' <<< "$baseline")"
overrides_baseline="$(sed -n 's/^OVERRIDES_SHA256=//p' <<< "$baseline")"
available_kb="$(sed -n 's/^GAMES_AVAILABLE_KB=//p' <<< "$baseline")"
storage_available_kb="$(sed -n 's/^STORAGE_AVAILABLE_KB=//p' <<< "$baseline")"
[[ "$ui_baseline" =~ ^[0-9a-f]{64}$ &&
   "$hardware_baseline" =~ ^[0-9a-f]{64}$ &&
   ( "$badge_baseline" == MISSING || "$badge_baseline" =~ ^[0-9a-f]{64}$ ) &&
   ( "$bezel_baseline" == MISSING || "$bezel_baseline" =~ ^[0-9a-f]{64}$ ) &&
   ( "$timezone_baseline" == MISSING || "$timezone_baseline" =~ ^[0-9a-f]{64}$ ) &&
   ( "$overrides_baseline" == MISSING || "$overrides_baseline" =~ ^[0-9a-f]{64}$ ) &&
   "$available_kb" =~ ^[0-9]+$ && "$storage_available_kb" =~ ^[0-9]+$ ]] || {
    echo "Invalid device baseline." >&2; exit 1;
}
(( available_kb * 1024 >= 2 * (ui_bytes + badge_bytes + bezel_bytes + hardware_bytes) )) || {
    echo "Insufficient GAMES space for staged generation and rollback." >&2; exit 1;
}
(( storage_available_kb * 1024 >= 2 * timezone_bytes + 65536 )) || {
    echo "Insufficient STORAGE space for atomic settings and rollback." >&2; exit 1;
}

if ! ssh_device sh -s -- "$stage_dir" "$candidate_manifest" "$timezone_stage" <<'REMOTE_STAGE'
set -eu
STAGE=$1
CANDIDATE=$2
TIMEZONE_STAGE=$3
umask 077
mkdir -p "$STAGE/.kiddos" "$STAGE/.kiddos-ui-assets" "${CANDIDATE%/*}"
: > "$CANDIDATE"
: > "$TIMEZONE_STAGE"
REMOTE_STAGE
then
    echo "Could not prepare remote staging paths; no installed files changed." >&2
    exit 1
fi

if ! ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$stage_dir/.kiddos/kiddos-ui'" < "$binary" ||
   ! ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$stage_dir/.kiddos/retropixel-server'" < "$hardware_binary" ||
   ! ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$stage_dir/.kiddos-ui-assets/kiddos-home-badge.png'" < "$badge" ||
   ! ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$stage_dir/.kiddos-ui-assets/kiddos-minimal-bezel.png'" < "$bezel" ||
   ! ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$candidate_manifest'" < "$candidate_local" ||
   ! ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$timezone_stage'" < "$timezone"; then
    echo "Component transfer failed; active files and manifest are unchanged." >&2
    exit 1
fi

if ! ssh_device sh -s -- \
    "$deploy_id" "$stage_dir" "$generation_dir" "$candidate_manifest" \
    "$ui_target" "$badge_target" "$hardware_target" "$timezone_target" "$bezel_target" \
    "$ui_backup" "$badge_backup" "$hardware_backup" "$timezone_backup" "$bezel_backup" \
    "$ui_expected" "$badge_expected" "$hardware_expected" "$timezone_expected" "$bezel_expected" \
    "$ui_baseline" "$badge_baseline" "$hardware_baseline" "$timezone_baseline" "$bezel_baseline" "$overrides_baseline" \
    <<'REMOTE_INSTALL'
set -eu
ID=$1; STAGE=$2; GENERATION=$3; CANDIDATE=$4
UI=$5; BADGE=$6; HARDWARE=$7; TIMEZONE=$8; BEZEL=$9
UI_BACKUP=${10}; BADGE_BACKUP=${11}; HARDWARE_BACKUP=${12}; TIMEZONE_BACKUP=${13}; BEZEL_BACKUP=${14}
UI_EXPECTED=${15}; BADGE_EXPECTED=${16}; HARDWARE_EXPECTED=${17}; TIMEZONE_EXPECTED=${18}; BEZEL_EXPECTED=${19}
UI_BEFORE=${20}; BADGE_BEFORE=${21}; HARDWARE_BEFORE=${22}; TIMEZONE_BEFORE=${23}; BEZEL_BEFORE=${24}
UPDATE_ROOT=/storage/roms/.kiddos-runtime-updates
ACTIVE=/storage/.config/kiddos/runtime-overrides.json
TIMEZONE_STAGE="$TIMEZONE.stage-$ID"
UPDATE_BACKUP="$ACTIVE.rollback-$ID"
OVERRIDES_BEFORE=${25}
if [ "$OVERRIDES_BEFORE" = MISSING ]; then UPDATE_BACKUP_STATE=ABSENT
else UPDATE_BACKUP_STATE="$UPDATE_BACKUP"; fi
ACTIVATION_ATTEMPTED=0
TIMEZONE_BACKUP_STATE=MISSING
BEZEL_BACKUP_STATE=MISSING

fail() { echo "ERROR=$*" >&2; exit 1; }
rollback() {
    echo 'Attempting transactional deployment rollback.' >&2
    rollback_failed=0
    if [ "$ACTIVATION_ATTEMPTED" = 1 ]; then
        if [ "$UPDATE_BACKUP_STATE" = ABSENT ]; then
            /usr/libexec/kiddos-runtime-integrity --rollback-update ABSENT || rollback_failed=1
        elif [ -f "$UPDATE_BACKUP" ]; then
            /usr/libexec/kiddos-runtime-integrity --rollback-update "$UPDATE_BACKUP" || rollback_failed=1
        fi
        systemctl restart kiddos-runtime-integrity.service || rollback_failed=1
    fi
    if [ "$TIMEZONE_BACKUP_STATE" = MISSING ]; then
        rm -f "$TIMEZONE" || rollback_failed=1
    elif [ -f "$TIMEZONE_BACKUP" ]; then
        timezone_restore="$TIMEZONE.restore-$ID"
        if cp -p "$TIMEZONE_BACKUP" "$timezone_restore" &&
           mv -f "$timezone_restore" "$TIMEZONE"; then :; else rollback_failed=1; fi
    fi
    if [ "$BEZEL_BACKUP_STATE" = MISSING ]; then
        rm -f "$BEZEL" || rollback_failed=1
    elif [ -f "$BEZEL_BACKUP" ]; then
        bezel_restore="$BEZEL.restore-$ID"
        if cp -p "$BEZEL_BACKUP" "$bezel_restore" &&
           mv -f "$bezel_restore" "$BEZEL"; then :; else rollback_failed=1; fi
    fi
    sync
    systemctl restart kiddos-hardware.service || rollback_failed=1
    systemctl restart kiddos-home.service || rollback_failed=1
    sleep 4
    systemctl is-active --quiet kiddos-home.service || rollback_failed=1
    set -- $(sha256sum "$UI"); [ "$1" = "$UI_BEFORE" ] || rollback_failed=1
    set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || rollback_failed=1
    if [ "$BADGE_BEFORE" = MISSING ]; then
        [ ! -e "$BADGE" ] || rollback_failed=1
    else
        set -- $(sha256sum "$BADGE"); [ "$1" = "$BADGE_BEFORE" ] || rollback_failed=1
    fi
    if [ "$BEZEL_BEFORE" = MISSING ]; then
        [ ! -e "$BEZEL" ] || rollback_failed=1
    else
        set -- $(sha256sum "$BEZEL"); [ "$1" = "$BEZEL_BEFORE" ] || rollback_failed=1
    fi
    if [ "$TIMEZONE_BACKUP_STATE" = MISSING ]; then
        [ ! -e "$TIMEZONE" ] || rollback_failed=1
    else
        set -- $(sha256sum "$TIMEZONE"); [ "$1" = "$TIMEZONE_BEFORE" ] || rollback_failed=1
    fi
    [ "$rollback_failed" -eq 0 ] && echo 'ROLLBACK=verified' || echo 'ROLLBACK=FAILED' >&2
    return "$rollback_failed"
}

if ! grep -Fq 'RUNTIME_UPDATE_PROTOCOL = "authorized-runtime-updates-v1"' /usr/libexec/kiddos-runtime-integrity; then
    fail 'installed integrity verifier changed or lacks persistent update support'
fi
FEATURES=$(/usr/libexec/kiddos-runtime-integrity --features) || fail 'installed integrity verifier could not report features'
[ "$FEATURES" = authorized-runtime-updates-v1 ] || fail 'installed integrity verifier reported an incompatible update protocol'
[ -f "$STAGE/.kiddos/kiddos-ui" ] && [ -f "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png" ] && [ -f "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png" ] && [ -f "$STAGE/.kiddos/retropixel-server" ] || fail 'runtime generation is incomplete'
set -- $(sha256sum "$STAGE/.kiddos/kiddos-ui"); [ "$1" = "$UI_EXPECTED" ] || fail 'staged executable checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos/retropixel-server"); [ "$1" = "$HARDWARE_EXPECTED" ] || fail 'staged hardware-service checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png"); [ "$1" = "$BADGE_EXPECTED" ] || fail 'staged badge checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png"); [ "$1" = "$BEZEL_EXPECTED" ] || fail 'staged gameplay bezel checksum mismatch'
set -- $(sha256sum "$CANDIDATE"); CANDIDATE_SHA=$1
set -- $(sha256sum "$UI"); [ "$1" = "$UI_BEFORE" ] || fail 'installed executable changed after preflight'
set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || fail 'hardware service changed after preflight'
if [ "$BADGE_BEFORE" = MISSING ]; then [ ! -e "$BADGE" ] || fail 'badge changed after preflight'
else set -- $(sha256sum "$BADGE"); [ "$1" = "$BADGE_BEFORE" ] || fail 'badge changed after preflight'; fi
if [ "$BEZEL_BEFORE" = MISSING ]; then [ ! -e "$BEZEL" ] || fail 'gameplay bezel changed after preflight'
else set -- $(sha256sum "$BEZEL"); [ "$1" = "$BEZEL_BEFORE" ] || fail 'gameplay bezel changed after preflight'; fi
if [ "$TIMEZONE_BEFORE" = MISSING ]; then [ ! -e "$TIMEZONE" ] || fail 'timezone changed after preflight'
else set -- $(sha256sum "$TIMEZONE"); [ "$1" = "$TIMEZONE_BEFORE" ] || fail 'timezone changed after preflight'; fi
if [ "$OVERRIDES_BEFORE" = MISSING ]; then [ ! -e "$ACTIVE" ] || fail 'active update manifest appeared after preflight'
else set -- $(sha256sum "$ACTIVE"); [ "$1" = "$OVERRIDES_BEFORE" ] || fail 'active update manifest changed after preflight'; fi
[ ! -e "$UI_BACKUP" ] && [ ! -e "$BADGE_BACKUP" ] && [ ! -e "$HARDWARE_BACKUP" ] && [ ! -e "$TIMEZONE_BACKUP" ] && [ ! -e "$BEZEL_BACKUP" ] || fail 'rollback snapshot already exists'
[ ! -e "$GENERATION" ] || fail 'runtime generation already exists'
cp -p "$UI" "$UI_BACKUP" || fail 'could not preserve executable rollback copy'
cp -p "$HARDWARE" "$HARDWARE_BACKUP" || fail 'could not preserve hardware-service rollback copy'
if [ "$BADGE_BEFORE" != MISSING ]; then cp -p "$BADGE" "$BADGE_BACKUP" || fail 'could not preserve badge rollback copy'; fi
if [ "$TIMEZONE_BEFORE" != MISSING ]; then cp -p "$TIMEZONE" "$TIMEZONE_BACKUP" || fail 'could not preserve timezone rollback copy'; fi
if [ "$BEZEL_BEFORE" != MISSING ]; then cp -p "$BEZEL" "$BEZEL_BACKUP" || fail 'could not preserve gameplay bezel rollback copy'; fi
TIMEZONE_BACKUP_STATE="$TIMEZONE_BEFORE"
BEZEL_BACKUP_STATE="$BEZEL_BEFORE"
set -- $(sha256sum "$UI_BACKUP"); [ "$1" = "$UI_BEFORE" ] || fail 'executable rollback copy checksum mismatch'
set -- $(sha256sum "$HARDWARE_BACKUP"); [ "$1" = "$HARDWARE_BEFORE" ] || fail 'hardware-service rollback copy checksum mismatch'
if [ "$BADGE_BEFORE" != MISSING ]; then set -- $(sha256sum "$BADGE_BACKUP"); [ "$1" = "$BADGE_BEFORE" ] || fail 'badge rollback copy checksum mismatch'; fi
if [ "$TIMEZONE_BEFORE" != MISSING ]; then set -- $(sha256sum "$TIMEZONE_BACKUP"); [ "$1" = "$TIMEZONE_BEFORE" ] || fail 'timezone rollback copy checksum mismatch'; fi
if [ "$BEZEL_BEFORE" != MISSING ]; then set -- $(sha256sum "$BEZEL_BACKUP"); [ "$1" = "$BEZEL_BEFORE" ] || fail 'gameplay bezel rollback copy checksum mismatch'; fi

chmod 755 "$STAGE/.kiddos/kiddos-ui"
chmod 755 "$STAGE/.kiddos/retropixel-server"
chmod 644 "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png"
chmod 644 "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png"
chmod 600 "$CANDIDATE" "$TIMEZONE_STAGE"
sync
mv "$STAGE" "$GENERATION" || fail 'could not atomically finish runtime generation staging'
sync
/usr/libexec/kiddos-runtime-integrity --validate-update "$CANDIDATE" || fail 'integrity verifier rejected complete staged generation'

timezone_tmp="$TIMEZONE.new-$ID"
cp "$TIMEZONE_STAGE" "$timezone_tmp" || fail 'could not stage timezone setting'
chmod 600 "$timezone_tmp"
sync
mv -f "$timezone_tmp" "$TIMEZONE" || fail 'could not commit timezone setting'
sync
rm -f "$TIMEZONE_STAGE"
sync

ACTIVATION_ATTEMPTED=1
if activation_output=$(/usr/libexec/kiddos-runtime-integrity --activate-update "$CANDIDATE"); then
    printf '%s\n' "$activation_output"
    UPDATE_BACKUP_STATE=$(printf '%s\n' "$activation_output" | sed -n 's/^ACTIVE_UPDATE_BACKUP=//p')
    [ -n "$UPDATE_BACKUP_STATE" ] || UPDATE_BACKUP_STATE=ABSENT
else
    rollback || echo 'CRITICAL=deployment rollback failed' >&2
    fail 'could not atomically activate runtime update manifest'
fi

if ! systemctl restart kiddos-runtime-integrity.service; then
    rollback || echo 'CRITICAL=deployment rollback failed' >&2
    fail 'integrity verification or runtime repair failed'
fi
set -- $(sha256sum "$UI"); [ "$1" = "$UI_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed executable checksum mismatch'; }
set -- $(sha256sum "$BADGE"); [ "$1" = "$BADGE_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed badge checksum mismatch'; }
set -- $(sha256sum "$BEZEL"); [ "$1" = "$BEZEL_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed gameplay bezel checksum mismatch'; }
set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed hardware-service checksum mismatch'; }
set -- $(sha256sum "$TIMEZONE"); [ "$1" = "$TIMEZONE_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed timezone checksum mismatch'; }
if ! systemctl restart kiddos-hardware.service; then rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'KiddOS hardware service failed to restart'; fi
if ! systemctl restart kiddos-home.service; then rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'KiddOS Home failed to restart'; fi
sleep 4
systemctl is-active --quiet kiddos-home.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'KiddOS Home did not stay active'; }
systemctl is-active --quiet kiddos-runtime-integrity.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'runtime integrity service inactive'; }
systemctl is-active --quiet kiddos-hardware.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'hardware service inactive'; }
systemctl is-active --quiet connman.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'ConnMan inactive'; }
systemctl is-active --quiet sshd.service || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'SSH inactive'; }
mountpoint -q /storage && mountpoint -q /storage/roms || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'storage mounts unhealthy'; }
set -- $(sha256sum "$UI"); echo "INSTALLED_UI_SHA256=$1"
set -- $(sha256sum "$BADGE"); echo "INSTALLED_BADGE_SHA256=$1"
set -- $(sha256sum "$BEZEL"); echo "INSTALLED_BEZEL_SHA256=$1"
set -- $(sha256sum "$HARDWARE"); echo "INSTALLED_HARDWARE_SHA256=$1"
set -- $(sha256sum "$TIMEZONE"); echo "INSTALLED_TIMEZONE_SHA256=$1"
set -- $(sha256sum "$ACTIVE"); echo "ACTIVE_UPDATE_MANIFEST_SHA256=$1"
echo "ROLLBACK_UI=$UI_BACKUP"
echo "ROLLBACK_HARDWARE=$HARDWARE_BACKUP"
echo "ROLLBACK_BADGE=$([ "$BADGE_BEFORE" = MISSING ] && echo ABSENT || echo "$BADGE_BACKUP")"
echo "ROLLBACK_BEZEL=$([ "$BEZEL_BEFORE" = MISSING ] && echo ABSENT || echo "$BEZEL_BACKUP")"
echo "ROLLBACK_TIMEZONE=$([ "$TIMEZONE_BEFORE" = MISSING ] && echo ABSENT || echo "$TIMEZONE_BACKUP")"
echo "ROLLBACK_UPDATE_MANIFEST=$UPDATE_BACKUP_STATE"
echo 'SERVICES=home,integrity,hardware,connman,ssh active'
echo 'STORAGE=mounted'
df -h /storage /storage/roms
REMOTE_INSTALL
then
    echo "Blue transactional deployment failed; inspect automatic rollback status." >&2
    exit 1
fi

echo "Blue Home header deployment succeeded with active runtime generation $generation_dir."
