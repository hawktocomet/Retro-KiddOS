#!/usr/bin/env bash
set -euo pipefail

remote="${KIDDOS_DEVICE:-}"
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$script_dir/../.." && pwd)"
binary="${KIDDOS_UI_BINARY:-$project_root/../Build-Workspace/build/arm64/kiddos-ui}"

if [[ -z "$remote" ]]; then
    echo "ERROR: Set KIDDOS_DEVICE=kiddos-blue (or root@192.168.0.89)." >&2
    exit 2
fi
if [[ ! -x "$binary" ]] || ! file "$binary" | grep -q 'ELF 64-bit LSB.*ARM aarch64'; then
    echo "ERROR: UI build must be an executable ARM64 binary: $binary" >&2
    exit 2
fi
for command_name in ssh sha256sum file; do
    command -v "$command_name" >/dev/null 2>&1 || {
        echo "ERROR: Required command not found: $command_name" >&2
        exit 2
    }
done

work="$(mktemp -d)"
control_path="$work/ssh-%C"
ssh_options=(-o ControlMaster=auto -o ControlPersist=60 -o Compression=yes \
    -o "ControlPath=$control_path" -o ConnectTimeout=10)
cleanup() {
    ssh "${ssh_options[@]}" -O exit "$remote" >/dev/null 2>&1 || true
    rm -rf -- "$work"
}
trap cleanup EXIT
ssh_device() { ssh "${ssh_options[@]}" "$remote" "$@"; }

target=/storage/roms/.kiddos/kiddos-ui
deploy_id="$(date +%Y%m%d-%H%M%S)-$$"
stage="$target.new-$deploy_id"
backup="$target.pre-stabilization-$deploy_id"
expected="$(sha256sum "$binary" | cut -d ' ' -f 1)"
bytes="$(stat -c '%s' "$binary")"

echo "===== BLUE UI DEPLOYMENT PREFLIGHT ====="
echo "Device: $remote"
echo "Local ARM64 UI: $binary"
echo "Expected SHA-256: $expected"
echo "Only target: $target"
echo "Rollback path: $backup"

if ! baseline="$(ssh_device sh -s <<'REMOTE_PREFLIGHT'
set -eu
TARGET=/storage/roms/.kiddos/kiddos-ui
[ -x "$TARGET" ] || { echo 'ERROR=existing UI is missing or not executable' >&2; exit 1; }
[ -d /storage/.config/kiddos ] || { echo 'ERROR=KiddOS config directory is missing' >&2; exit 1; }
mountpoint -q /storage || { echo 'ERROR=STORAGE is not mounted' >&2; exit 1; }
mountpoint -q /storage/roms || { echo 'ERROR=GAMES is not mounted' >&2; exit 1; }
HOME_UNIT=
for candidate in kiddos-home.service kiddos-early.service; do
    if systemctl is-active --quiet "$candidate"; then HOME_UNIT=$candidate; break; fi
done
[ -n "$HOME_UNIT" ] || { echo 'ERROR=no active KiddOS Home service found' >&2; exit 1; }
for unit in kiddos-hardware.service connman.service sshd.service; do
    systemctl is-active --quiet "$unit" || {
        echo "ERROR=required service is not active: $unit" >&2
        exit 1
    }
done
set -- $(sha256sum "$TARGET")
printf 'HOME_UNIT=%s\n' "$HOME_UNIT"
printf 'UI_SHA256=%s\n' "$1"
printf 'UI_MODE_OWNER=%s\n' "$(ls -ldn "$TARGET")"
set -- $(wc -c < "$TARGET")
printf 'UI_BYTES=%s\n' "$1"
printf 'GAMES_AVAILABLE_KB=%s\n' "$(df -Pk /storage/roms | awk 'NR == 2 {print $4}')"
printf 'JOURNAL_STORAGE=%s\n' "$(systemctl is-active kiddos-journal-storage.service 2>/dev/null || true)"
printf 'STORAGE_FS=%s\n' "$(df -P /storage | awk 'NR == 2 {print $1}')"
printf 'GAMES_FS=%s\n' "$(df -P /storage/roms | awk 'NR == 2 {print $1}')"
REMOTE_PREFLIGHT
)"; then
    echo "ERROR: Blue preflight failed; no device files were changed." >&2
    exit 1
fi
printf '%s\n' "$baseline"

home_unit="$(sed -n 's/^HOME_UNIT=//p' <<< "$baseline")"
baseline_hash="$(sed -n 's/^UI_SHA256=//p' <<< "$baseline")"
available_kb="$(sed -n 's/^GAMES_AVAILABLE_KB=//p' <<< "$baseline")"
[[ "$home_unit" == kiddos-home.service || "$home_unit" == kiddos-early.service ]] || {
    echo "ERROR: Unexpected active KiddOS service returned by Blue." >&2
    exit 1
}
[[ "$baseline_hash" =~ ^[0-9a-f]{64}$ && "$available_kb" =~ ^[0-9]+$ ]] || {
    echo "ERROR: Blue returned an invalid baseline record." >&2
    exit 1
}
if (( available_kb * 1024 < bytes * 2 )); then
    echo "ERROR: GAMES does not have enough space for staging and rollback." >&2
    exit 1
fi

if ! ssh "${ssh_options[@]}" "$remote" \
        "umask 077; cat > '$stage'" < "$binary"; then
    echo "ERROR: UI transfer failed; the installed executable was not changed." >&2
    ssh_device rm -f "$stage" >/dev/null 2>&1 || true
    exit 1
fi

if ! ssh_device sh -s -- "$stage" "$target" "$backup" "$expected" \
        "$baseline_hash" "$home_unit" <<'REMOTE_INSTALL'
set -eu
STAGE=$1
TARGET=$2
BACKUP=$3
EXPECTED=$4
BASELINE=$5
HOME_UNIT=$6
fail() { echo "ERROR=$*" >&2; exit 1; }
restore_previous() {
    systemctl stop "$HOME_UNIT" >/dev/null 2>&1 || true
    cp -p "$BACKUP" "$TARGET" || return 1
    systemctl start "$HOME_UNIT" || return 1
    sleep 4
    systemctl is-active --quiet "$HOME_UNIT" || return 1
    set -- $(sha256sum "$TARGET")
    [ "$1" = "$BASELINE" ] || return 1
    echo "ROLLBACK_SHA256=$1"
}
[ -x "$TARGET" ] || fail 'installed UI disappeared after preflight'
[ -f "$STAGE" ] || fail 'staged UI is missing'
set -- $(sha256sum "$STAGE")
[ "$1" = "$EXPECTED" ] || { rm -f "$STAGE"; fail 'staged UI checksum mismatch'; }
set -- $(sha256sum "$TARGET")
[ "$1" = "$BASELINE" ] || { rm -f "$STAGE"; fail 'installed UI changed after preflight'; }
[ ! -e "$BACKUP" ] || { rm -f "$STAGE"; fail 'rollback path already exists'; }
cp -p "$TARGET" "$BACKUP" || { rm -f "$STAGE"; fail 'could not retain rollback executable'; }
sync
set -- $(sha256sum "$BACKUP")
[ "$1" = "$BASELINE" ] || { rm -f "$STAGE"; fail 'rollback copy checksum mismatch'; }
chmod 755 "$STAGE" || { rm -f "$STAGE"; fail 'could not set staged UI permissions'; }
systemctl stop "$HOME_UNIT" || { rm -f "$STAGE"; fail 'could not stop KiddOS Home'; }
if ! mv "$STAGE" "$TARGET" || ! chmod 755 "$TARGET"; then
    restore_previous || echo 'CRITICAL=automatic rollback failed' >&2
    fail 'could not install the new UI executable'
fi
sync
set -- $(sha256sum "$TARGET")
if [ "$1" != "$EXPECTED" ]; then
    restore_previous || echo 'CRITICAL=automatic rollback failed' >&2
    fail 'installed UI checksum mismatch'
fi
if ! systemctl start "$HOME_UNIT"; then
    restore_previous || echo 'CRITICAL=automatic rollback failed' >&2
    fail 'KiddOS Home failed to start'
fi
sleep 4
if ! systemctl is-active --quiet "$HOME_UNIT"; then
    restore_previous || echo 'CRITICAL=automatic rollback failed' >&2
    fail 'KiddOS Home did not remain active'
fi
for unit in kiddos-hardware.service connman.service sshd.service; do
    if ! systemctl is-active --quiet "$unit"; then
        restore_previous || echo 'CRITICAL=automatic rollback failed' >&2
        fail "required service failed after deployment: $unit"
    fi
done
if ! mountpoint -q /storage || ! mountpoint -q /storage/roms; then
    restore_previous || echo 'CRITICAL=automatic rollback failed' >&2
    fail 'storage mount health check failed'
fi
set -- $(sha256sum "$TARGET")
echo "INSTALLED_SHA256=$1"
echo "ROLLBACK_BACKUP=$BACKUP"
echo "HOME_UNIT=$HOME_UNIT"
echo "CORE_SERVICES=active"
echo "STORAGE_HEALTH=mounted"
DF_STATE=$(df -h /storage /storage/roms) || {
    restore_previous || echo 'CRITICAL=automatic rollback failed' >&2
    fail 'storage free-space health check failed'
}
printf '%s\n' "$DF_STATE"
echo "JOURNAL_STORAGE=$(systemctl is-active kiddos-journal-storage.service 2>/dev/null || true)"
REMOTE_INSTALL
then
    echo "ERROR: UI deployment failed. Inspect the automatic rollback result." >&2
    exit 1
fi

echo "Blue UI deployment succeeded. The rollback executable remains at $backup."
