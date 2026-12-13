#!/usr/bin/env bash
set -euo pipefail

remote="${KIDDOS_DEVICE:-}"
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_root="$(cd -- "$script_dir/../.." && pwd)"
binary="${KIDDOS_UI_BINARY:-$project_root/../Build-Workspace/build/arm64/kiddos-ui}"
badge="$script_dir/assets/branding/kiddos-home-badge.png"
bezel="$script_dir/assets/bezels/kiddos-minimal-bezel.png"
platform_icons="$script_dir/assets/platform-icons/platform-icons.png"
bezel_source_root="$project_root/design/kiddos-bezels"
bezel_manifest="$bezel_source_root/viewports.json"
bezel_keys=(gb gbc gba nes snes mastersystem genesis ngp ngpc arcade-horizontal arcade-vertical)
bezel_sources=()
[[ -n "$remote" ]] || { echo "Set KIDDOS_DEVICE=kiddos-blue." >&2; exit 2; }
[[ -x "$binary" ]] && file "$binary" | grep -q 'ELF 64-bit LSB.*ARM aarch64' || {
    echo "Expected an executable ARM64 UI binary: $binary" >&2; exit 2;
}
[[ -f "$badge" && -f "$bezel" && -f "$platform_icons" && -f "$bezel_manifest" ]] || {
    echo "A required KiddOS runtime asset or bezel manifest is missing." >&2; exit 2;
}
for key in "${bezel_keys[@]}"; do
    source="$bezel_source_root/$key.png"
    [[ -f "$source" ]] || { echo "Missing approved bezel asset: $source" >&2; exit 2; }
    bezel_sources+=("$source")
done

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
platform_icons_target=/storage/roms/.kiddos-ui-assets/platform-icons.png
update_root=/storage/roms/.kiddos-runtime-updates
stage_dir="$update_root/.staging-$deploy_id"
generation_dir="$update_root/$deploy_id"
active_manifest=/storage/.config/kiddos/runtime-overrides.json
candidate_manifest="$active_manifest.new-$deploy_id"
ui_backup="$ui_target.pre-ui-update-$deploy_id"
badge_backup="$badge_target.pre-ui-update-$deploy_id"
bezel_backup="$bezel_target.pre-ui-update-$deploy_id"
platform_icons_backup="$platform_icons_target.pre-ui-update-$deploy_id"
gameplay_bezel_state="$work/gameplay-bezel-state.tsv"
gameplay_bezel_sources="$work/gameplay-bezel-sources.tsv"
theme_bezel_state="$work/theme-bezel-state.tsv"
theme_bezel_sources_file="$work/theme-bezel-sources.tsv"
stage_reuse_file="$work/stage-reuse.txt"
theme_bezel_relative_paths=()
theme_bezel_sources=()
theme_bezel_expected=()
theme_bezel_before=()

python3 - "$bezel_source_root" "$bezel_manifest" \
    "$theme_bezel_sources_file" <<'PY'
import json
from pathlib import Path
import re
import sys

root = Path(sys.argv[1]).resolve()
sys.path.insert(0, str(root.parent.parent / "tools/release-image"))
from gameplay_bezels import theme_runtime_filename

manifest = json.loads(Path(sys.argv[2]).read_text(encoding="utf-8"))
output = Path(sys.argv[3])
records = []
for bezel_key, definition in manifest.items():
    for theme, relative in definition.get("theme_assets", {}).items():
        path = Path(relative)
        if (not re.fullmatch(r"[a-z0-9-]+", bezel_key) or
                not re.fullmatch(r"[A-Za-z][A-Za-z0-9_-]*", theme) or
                path.is_absolute() or
                any(part in ("", ".", "..") for part in path.parts)):
            raise SystemExit(f"unsafe theme bezel asset: {bezel_key}/{theme}")
        candidate = root / path
        source = candidate.resolve()
        if (root not in source.parents or not candidate.is_file() or
                candidate.is_symlink()):
            raise SystemExit(f"missing or unsafe theme bezel source: {candidate}")
        records.append((theme_runtime_filename(bezel_key, theme), str(source)))
if len(records) != 80 or len({relative for relative, _ in records}) != len(records):
    raise SystemExit(f"expected 80 unique theme bezel assets, found {len(records)}")
output.write_text("".join(f"{relative}\t{source}\n"
                          for relative, source in records), encoding="utf-8")
PY
while IFS=$'\t' read -r relative source; do
    theme_bezel_relative_paths+=("$relative")
    theme_bezel_sources+=("$source")
done < "$theme_bezel_sources_file"

ui_expected="$(sha256sum "$binary" | cut -d ' ' -f 1)"
badge_expected="$(sha256sum "$badge" | cut -d ' ' -f 1)"
bezel_expected="$(sha256sum "$bezel" | cut -d ' ' -f 1)"
platform_icons_expected="$(sha256sum "$platform_icons" | cut -d ' ' -f 1)"
ui_bytes="$(stat -c '%s' "$binary")"
badge_bytes="$(stat -c '%s' "$badge")"
bezel_bytes="$(stat -c '%s' "$bezel")"
platform_icons_bytes="$(stat -c '%s' "$platform_icons")"
candidate_local="$work/runtime-overrides.json.new-$deploy_id"
for index in "${!bezel_keys[@]}"; do
    printf '%s\t%s\n' "${bezel_keys[$index]}" "${bezel_sources[$index]}" \
        >> "$gameplay_bezel_sources"
done

python3 - "$candidate_local" "$deploy_id" "$binary" "$badge" "$bezel" "$gameplay_bezel_sources" "$platform_icons" "$theme_bezel_sources_file" <<'PY'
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
    (".kiddos-ui-assets/platform-icons.png", Path(sys.argv[7]), 0o644),
]
for line in Path(sys.argv[6]).read_text(encoding="utf-8").splitlines():
    key, source = line.split("\t", 1)
    files.append((f".kiddos-ui-assets/kiddos-bezel-{key}.png",
                  Path(source), 0o644))
for line in Path(sys.argv[8]).read_text(encoding="utf-8").splitlines():
    runtime_name, source = line.split("\t", 1)
    files.append((f".kiddos-ui-assets/{runtime_name}", Path(source), 0o644))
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
echo "Platform icon sheet SHA-256: $platform_icons_expected"
echo "Gameplay bezel SHA-256: $bezel_expected"
echo "Approved gameplay bezel assets: ${#bezel_keys[@]}"
echo "Current hardware service will be preserved; the installed integrity policy does not authorize replacing it."
echo "UI rollback snapshot: $ui_backup"

baseline="$(ssh_device sh -s -- "${theme_bezel_relative_paths[@]}" <<'REMOTE_PREFLIGHT'
set -eu
sha256_file() { sha256sum "$1" | awk 'NR == 1 { print $1 }'; }
UI=/storage/roms/.kiddos/kiddos-ui
HARDWARE=/storage/roms/.kiddos/retropixel-server
BADGE=/storage/roms/.kiddos-ui-assets/kiddos-home-badge.png
BEZEL=/storage/roms/.kiddos-ui-assets/kiddos-minimal-bezel.png
PLATFORM_ICONS=/storage/roms/.kiddos-ui-assets/platform-icons.png
INTEGRITY=/usr/libexec/kiddos-runtime-integrity
[ -x "$UI" ] && [ -x "$HARDWARE" ] && [ -x "$INTEGRITY" ] || { echo 'ERROR=KiddOS runtime or integrity verifier missing' >&2; exit 1; }
mountpoint -q /storage && mountpoint -q /storage/roms || { echo 'ERROR=storage mount missing' >&2; exit 1; }
grep -Fq 'RUNTIME_UPDATE_PROTOCOL = "authorized-runtime-updates-v1"' "$INTEGRITY" || { echo 'ERROR=installed runtime update protocol missing' >&2; exit 3; }
FEATURES=$("$INTEGRITY" --features) || { echo 'ERROR=integrity feature query failed' >&2; exit 3; }
[ "$FEATURES" = authorized-runtime-updates-v1 ] || { echo 'ERROR=incompatible runtime update protocol' >&2; exit 3; }
systemctl is-active --quiet kiddos-runtime-integrity.service || { echo 'ERROR=integrity service inactive' >&2; exit 1; }
systemctl is-active --quiet kiddos-home.service || { echo 'ERROR=KiddOS Home inactive' >&2; exit 1; }
if pgrep -x retroarch >/dev/null 2>&1; then echo 'ERROR=RetroArch gameplay is active; refusing to restart KiddOS Home' >&2; exit 1; fi
systemctl is-active --quiet kiddos-hardware.service || { echo 'ERROR=hardware service inactive' >&2; exit 1; }
systemctl is-active --quiet connman.service || { echo 'ERROR=ConnMan inactive' >&2; exit 1; }
systemctl is-active --quiet sshd.service || { echo 'ERROR=SSH inactive' >&2; exit 1; }
printf 'UI_SHA256=%s\n' "$(sha256_file "$UI")"
printf 'HARDWARE_SHA256=%s\n' "$(sha256_file "$HARDWARE")"
if [ -f "$BADGE" ]; then printf 'BADGE_SHA256=%s\n' "$(sha256_file "$BADGE")"; else printf 'BADGE_SHA256=MISSING\n'; fi
if [ -f "$BEZEL" ]; then printf 'BEZEL_SHA256=%s\n' "$(sha256_file "$BEZEL")"; else printf 'BEZEL_SHA256=MISSING\n'; fi
if [ -f "$PLATFORM_ICONS" ]; then printf 'PLATFORM_ICONS_SHA256=%s\n' "$(sha256_file "$PLATFORM_ICONS")"; else printf 'PLATFORM_ICONS_SHA256=MISSING\n'; fi
ASSET_DIR=/storage/roms/.kiddos-ui-assets
index=0
for key in gb gbc gba nes snes mastersystem genesis ngp ngpc arcade-horizontal arcade-vertical; do
    path="$ASSET_DIR/kiddos-bezel-$key.png"
    if [ -f "$path" ]; then printf 'GAMEPLAY_BEZEL_%s_SHA256=%s\n' "$index" "$(sha256_file "$path")"
    else printf 'GAMEPLAY_BEZEL_%s_SHA256=MISSING\n' "$index"; fi
    index=$((index + 1))
done
index=0
for relative in "$@"; do
    case "/$relative/" in
        *"/../"*|*"/./"*|*"//"*) echo 'ERROR=unsafe theme bezel path' >&2; exit 1 ;;
    esac
    path="$ASSET_DIR/$relative"
    parent=${path%/*}
    while [ "$parent" != "$ASSET_DIR" ]; do
        [ ! -L "$parent" ] || { echo "ERROR=theme bezel parent is a symlink: $parent" >&2; exit 1; }
        parent=${parent%/*}
    done
    [ ! -L "$path" ] || { echo "ERROR=theme bezel target is a symlink: $relative" >&2; exit 1; }
    if [ -e "$path" ] && [ ! -f "$path" ]; then
        echo "ERROR=theme bezel target is not a regular file: $relative" >&2
        exit 1
    fi
    if [ -f "$path" ]; then
        printf 'THEME_BEZEL_%s_SHA256=%s\n' "$index" "$(sha256_file "$path")"
    else
        printf 'THEME_BEZEL_%s_SHA256=MISSING\n' "$index"
    fi
    index=$((index + 1))
done
if [ -f /storage/.config/kiddos/runtime-overrides.json ]; then printf 'OVERRIDES_SHA256=%s\n' "$(sha256_file /storage/.config/kiddos/runtime-overrides.json)"; else printf 'OVERRIDES_SHA256=MISSING\n'; fi
printf 'GAMES_AVAILABLE_KB=%s\n' "$(df -Pk /storage/roms | awk 'NR == 2 {print $4}')"
REMOTE_PREFLIGHT
)"
printf '%s\n' "$baseline"

ui_before="$(sed -n 's/^UI_SHA256=//p' <<< "$baseline")"
hardware_before="$(sed -n 's/^HARDWARE_SHA256=//p' <<< "$baseline")"
badge_before="$(sed -n 's/^BADGE_SHA256=//p' <<< "$baseline")"
bezel_before="$(sed -n 's/^BEZEL_SHA256=//p' <<< "$baseline")"
platform_icons_before="$(sed -n 's/^PLATFORM_ICONS_SHA256=//p' <<< "$baseline")"
overrides_before="$(sed -n 's/^OVERRIDES_SHA256=//p' <<< "$baseline")"
available_kb="$(sed -n 's/^GAMES_AVAILABLE_KB=//p' <<< "$baseline")"
[[ "$ui_before" =~ ^[0-9a-f]{64}$ && "$hardware_before" =~ ^[0-9a-f]{64}$ &&
   ( "$badge_before" == MISSING || "$badge_before" =~ ^[0-9a-f]{64}$ ) &&
   ( "$bezel_before" == MISSING || "$bezel_before" =~ ^[0-9a-f]{64}$ ) &&
   ( "$platform_icons_before" == MISSING || "$platform_icons_before" =~ ^[0-9a-f]{64}$ ) &&
   ( "$overrides_before" == MISSING || "$overrides_before" =~ ^[0-9a-f]{64}$ ) &&
   "$available_kb" =~ ^[0-9]+$ ]] || { echo "Invalid device baseline." >&2; exit 1; }
gameplay_bezel_bytes=0
: > "$gameplay_bezel_state"
for index in "${!bezel_keys[@]}"; do
    key="${bezel_keys[$index]}"
    source="${bezel_sources[$index]}"
    expected="$(sha256sum "$source" | cut -d ' ' -f 1)"
    bytes="$(stat -c '%s' "$source")"
    before="$(sed -n "s/^GAMEPLAY_BEZEL_${index}_SHA256=//p" <<< "$baseline")"
    [[ "$before" == MISSING || "$before" =~ ^[0-9a-f]{64}$ ]] || {
        echo "Invalid device bezel baseline for $key." >&2; exit 1;
    }
    gameplay_bezel_expected+=("$expected")
    gameplay_bezel_before+=("$before")
    gameplay_bezel_bytes=$((gameplay_bezel_bytes + bytes))
    printf '%s %s %s\n' "$key" "$expected" "$before" >> "$gameplay_bezel_state"
done
theme_bezel_bytes=0
: > "$theme_bezel_state"
for index in "${!theme_bezel_relative_paths[@]}"; do
    relative="${theme_bezel_relative_paths[$index]}"
    source="${theme_bezel_sources[$index]}"
    expected="$(sha256sum "$source" | cut -d ' ' -f 1)"
    bytes="$(stat -c '%s' "$source")"
    before="$(sed -n "s/^THEME_BEZEL_${index}_SHA256=//p" <<< "$baseline")"
    [[ "$before" == MISSING || "$before" =~ ^[0-9a-f]{64}$ ]] || {
        echo "Invalid device theme bezel baseline for $relative." >&2; exit 1;
    }
    theme_bezel_bytes=$((theme_bezel_bytes + bytes))
    theme_bezel_expected+=("$expected")
    theme_bezel_before+=("$before")
    printf '%s %s %s\n' "$relative" "$expected" "$before" \
        >> "$theme_bezel_state"
done
gameplay_bezel_bytes=$((gameplay_bezel_bytes + theme_bezel_bytes))
echo "Theme bezel assets: ${#theme_bezel_relative_paths[@]} (${theme_bezel_bytes} bytes)"

# Existing assets with the exact approved digest are copied on-device into the
# new staged generation. This retains the complete authorized manifest while
# avoiding retransmission of unchanged approved artwork over Wi-Fi.
: > "$stage_reuse_file"
for pair in \
    "kiddos-home-badge.png:$badge_expected:$badge_before" \
    "kiddos-minimal-bezel.png:$bezel_expected:$bezel_before" \
    "platform-icons.png:$platform_icons_expected:$platform_icons_before"; do
    relative="${pair%%:*}"
    remainder="${pair#*:}"
    expected="${remainder%%:*}"
    before="${remainder#*:}"
    [[ "$before" == "$expected" ]] && printf '%s\n' "$relative" \
        >> "$stage_reuse_file"
done
for index in "${!bezel_keys[@]}"; do
    relative="kiddos-bezel-${bezel_keys[$index]}.png"
    [[ "${gameplay_bezel_before[$index]}" == "${gameplay_bezel_expected[$index]}" ]] && \
        printf '%s\n' "$relative" >> "$stage_reuse_file"
done
for index in "${!theme_bezel_relative_paths[@]}"; do
    [[ "${theme_bezel_before[$index]}" == "${theme_bezel_expected[$index]}" ]] && \
        printf '%s\n' "${theme_bezel_relative_paths[$index]}" \
            >> "$stage_reuse_file"
done
(( available_kb * 1024 >= 2 * (ui_bytes + badge_bytes + bezel_bytes + platform_icons_bytes + gameplay_bezel_bytes) )) || {
    echo "Insufficient GAMES space for staged generation and rollback." >&2; exit 1;
}

ssh_device sh -s -- "$stage_dir" "$candidate_manifest" <<'REMOTE_STAGE'
set -eu
STAGE=$1; CANDIDATE=$2
umask 077
mkdir -p "$STAGE/.kiddos" "$STAGE/.kiddos-ui-assets" "${CANDIDATE%/*}"
: > "$CANDIDATE"
REMOTE_STAGE

ssh_device "umask 077; cat > '$stage_dir/.stage-reuse-list'" < "$stage_reuse_file"
ssh_device sh -s -- "$stage_dir" /storage/roms/.kiddos-ui-assets <<'REMOTE_REUSE'
set -eu
STAGE=$1
LIVE=$2
while IFS= read -r relative; do
    [ -n "$relative" ] || continue
    case "$relative" in
        /*|../*|*/../*|*/..|*"/./"*) echo "unsafe staged asset path" >&2; exit 1 ;;
    esac
    source="$LIVE/$relative"
    destination="$STAGE/.kiddos-ui-assets/$relative"
    [ -f "$source" ] && [ ! -L "$source" ] || {
        echo "verified reusable asset disappeared: $relative" >&2; exit 1;
    }
    mkdir -p "${destination%/*}"
    cp -p "$source" "$destination"
done < "$STAGE/.stage-reuse-list"
rm -f -- "$STAGE/.stage-reuse-list"
REMOTE_REUSE

gzip -1 -c "$binary" | ssh "${ssh_options[@]}" "$remote" \
    "gzip -dc > '$stage_dir/.kiddos/kiddos-ui'"
stage_changed_asset() {
    local source="$1" relative="$2" expected="$3" before="$4"
    [[ "$before" == "$expected" ]] && return 0
    local target="$stage_dir/.kiddos-ui-assets/$relative"
    if [[ "$relative" == */* ]]; then
        ssh_device mkdir -p "${target%/*}"
    fi
    ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$target'" < "$source"
}
stage_changed_asset "$badge" kiddos-home-badge.png "$badge_expected" "$badge_before"
stage_changed_asset "$bezel" kiddos-minimal-bezel.png "$bezel_expected" "$bezel_before"
stage_changed_asset "$platform_icons" platform-icons.png \
    "$platform_icons_expected" "$platform_icons_before"
for index in "${!bezel_keys[@]}"; do
    name="kiddos-bezel-${bezel_keys[$index]}.png"
    stage_changed_asset "${bezel_sources[$index]}" "$name" \
        "${gameplay_bezel_expected[$index]}" "${gameplay_bezel_before[$index]}"
done
for index in "${!theme_bezel_relative_paths[@]}"; do
    relative="${theme_bezel_relative_paths[$index]}"
    stage_changed_asset "${theme_bezel_sources[$index]}" "$relative" \
        "${theme_bezel_expected[$index]}" "${theme_bezel_before[$index]}"
done
ssh "${ssh_options[@]}" "$remote" \
    "umask 077; cat > '$stage_dir/.gameplay-bezel-state'" \
    < "$gameplay_bezel_state"
ssh "${ssh_options[@]}" "$remote" \
    "umask 077; cat > '$stage_dir/.theme-bezel-state'" \
    < "$theme_bezel_state"
ssh "${ssh_options[@]}" "$remote" "umask 077; cat > '$candidate_manifest'" < "$candidate_local"

ssh_device sh -s -- \
    "$deploy_id" "$stage_dir" "$generation_dir" "$candidate_manifest" \
    "$ui_target" "$badge_target" "$bezel_target" \
    "$ui_backup" "$badge_backup" "$bezel_backup" \
    "$ui_expected" "$badge_expected" "$bezel_expected" \
    "$ui_before" "$badge_before" "$bezel_before" "$hardware_before" "$overrides_before" \
    "$platform_icons_target" "$platform_icons_backup" \
    "$platform_icons_expected" "$platform_icons_before" \
    "${#theme_bezel_relative_paths[@]}" \
    <<'REMOTE_INSTALL'
set -eu
ID=$1; STAGE=$2; GENERATION=$3; CANDIDATE=$4
UI=$5; BADGE=$6; BEZEL=$7
UI_BACKUP=$8; BADGE_BACKUP=$9; BEZEL_BACKUP=${10}
UI_EXPECTED=${11}; BADGE_EXPECTED=${12}; BEZEL_EXPECTED=${13}
UI_BEFORE=${14}; BADGE_BEFORE=${15}; BEZEL_BEFORE=${16}; HARDWARE_BEFORE=${17}; OVERRIDES_BEFORE=${18}
PLATFORM_ICONS=${19}; PLATFORM_ICONS_BACKUP=${20}; PLATFORM_ICONS_EXPECTED=${21}; PLATFORM_ICONS_BEFORE=${22}
THEME_ASSET_COUNT_EXPECTED=${23}
ASSET_KEYS_EXPECTED='gb gbc gba nes snes mastersystem genesis ngp ngpc arcade-horizontal arcade-vertical'
HARDWARE=/storage/roms/.kiddos/retropixel-server
ASSET_DIR=/storage/roms/.kiddos-ui-assets
UPDATE_ROOT=/storage/roms/.kiddos-runtime-updates
ACTIVE=/storage/.config/kiddos/runtime-overrides.json
ASSET_STATE="$STAGE/.gameplay-bezel-state"
THEME_STATE="$STAGE/.theme-bezel-state"
UPDATE_BACKUP="$ACTIVE.rollback-$ID"
if [ "$OVERRIDES_BEFORE" = MISSING ]; then UPDATE_BACKUP_STATE=ABSENT
else UPDATE_BACKUP_STATE="$UPDATE_BACKUP"; fi
ACTIVATION_ATTEMPTED=0

asset_expected() { awk -v key="$1" '$1 == key { print $2 }' "$ASSET_STATE"; }
asset_before() { awk -v key="$1" '$1 == key { print $3 }' "$ASSET_STATE"; }
theme_asset_expected() { awk -v path="$1" '$1 == path { print $2 }' "$THEME_STATE"; }
theme_asset_before() { awk -v path="$1" '$1 == path { print $3 }' "$THEME_STATE"; }
asset_keys() {
    awk 'NF != 3 { exit 1 } { printf "%s%s", separator, $1; separator = " " }
         END { printf "%c", 10 }' "$ASSET_STATE"
}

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
    for key in $ASSET_KEYS; do
        target="$ASSET_DIR/kiddos-bezel-$key.png"
        backup="$target.pre-ui-update-$ID"
        before=$(asset_before "$key")
        if [ "$before" = MISSING ]; then
            rm -f "$target" || failed=1
        elif [ -f "$backup" ]; then
            cp -p "$backup" "$target.restore-$ID" &&
                mv -f "$target.restore-$ID" "$target" || failed=1
        else
            failed=1
        fi
    done
    while read -r relative expected before; do
        target="$ASSET_DIR/$relative"
        backup="$target.pre-ui-update-$ID"
        if [ "$before" = MISSING ]; then
            rm -f "$target" || failed=1
        elif [ -f "$backup" ]; then
            cp -p "$backup" "$target.restore-$ID" &&
                mv -f "$target.restore-$ID" "$target" || failed=1
        else
            failed=1
        fi
    done < "$THEME_STATE"
    if [ "$BADGE_BEFORE" = MISSING ]; then rm -f "$BADGE" || failed=1
    elif [ -f "$BADGE_BACKUP" ]; then cp -p "$BADGE_BACKUP" "$BADGE.restore-$ID" && mv -f "$BADGE.restore-$ID" "$BADGE" || failed=1
    else failed=1; fi
    if [ "$BEZEL_BEFORE" = MISSING ]; then rm -f "$BEZEL" || failed=1
    elif [ -f "$BEZEL_BACKUP" ]; then cp -p "$BEZEL_BACKUP" "$BEZEL.restore-$ID" && mv -f "$BEZEL.restore-$ID" "$BEZEL" || failed=1
    else failed=1; fi
    if [ "$PLATFORM_ICONS_BEFORE" = MISSING ]; then rm -f "$PLATFORM_ICONS" || failed=1
    elif [ -f "$PLATFORM_ICONS_BACKUP" ]; then cp -p "$PLATFORM_ICONS_BACKUP" "$PLATFORM_ICONS.restore-$ID" && mv -f "$PLATFORM_ICONS.restore-$ID" "$PLATFORM_ICONS" || failed=1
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
    if [ "$PLATFORM_ICONS_BEFORE" = MISSING ]; then [ ! -e "$PLATFORM_ICONS" ] || failed=1
    else set -- $(sha256sum "$PLATFORM_ICONS"); [ "$1" = "$PLATFORM_ICONS_BEFORE" ] || failed=1; fi
    for key in $ASSET_KEYS; do
        target="$ASSET_DIR/kiddos-bezel-$key.png"
        before=$(asset_before "$key")
        if [ "$before" = MISSING ]; then [ ! -e "$target" ] || failed=1
        else set -- $(sha256sum "$target"); [ "$1" = "$before" ] || failed=1; fi
    done
    while read -r relative expected before; do
        target="$ASSET_DIR/$relative"
        if [ "$before" = MISSING ]; then
            [ ! -e "$target" ] || failed=1
        else
            set -- $(sha256sum "$target"); [ "$1" = "$before" ] || failed=1
        fi
    done < "$THEME_STATE"
    set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || failed=1
    [ "$failed" -eq 0 ] && echo 'ROLLBACK=verified' || echo 'ROLLBACK=FAILED' >&2
    return "$failed"
}

INTEGRITY=/usr/libexec/kiddos-runtime-integrity
FEATURES=$("$INTEGRITY" --features) || fail 'installed verifier feature query failed'
[ "$FEATURES" = authorized-runtime-updates-v1 ] || fail 'installed verifier protocol changed'
[ -f "$STAGE/.kiddos/kiddos-ui" ] && [ -f "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png" ] && [ -f "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png" ] && [ -f "$STAGE/.kiddos-ui-assets/platform-icons.png" ] && [ -f "$ASSET_STATE" ] && [ -f "$THEME_STATE" ] || fail 'incomplete UI generation'
ASSET_KEYS=$(asset_keys) || fail 'invalid gameplay bezel checksum state'
[ "$ASSET_KEYS" = "$ASSET_KEYS_EXPECTED" ] || fail 'gameplay bezel checksum state does not cover the approved collection'
THEME_ASSET_COUNT=$(awk 'NF != 3 { exit 1 } { count++ } END { print count + 0 }' "$THEME_STATE") || fail 'invalid theme bezel checksum state'
[ "$THEME_ASSET_COUNT" = "$THEME_ASSET_COUNT_EXPECTED" ] || fail 'theme bezel checksum state does not cover all supplied variants'
set -- $(sha256sum "$STAGE/.kiddos/kiddos-ui"); [ "$1" = "$UI_EXPECTED" ] || fail 'staged UI checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png"); [ "$1" = "$BADGE_EXPECTED" ] || fail 'staged badge checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png"); [ "$1" = "$BEZEL_EXPECTED" ] || fail 'staged bezel checksum mismatch'
set -- $(sha256sum "$STAGE/.kiddos-ui-assets/platform-icons.png"); [ "$1" = "$PLATFORM_ICONS_EXPECTED" ] || fail 'staged platform icon checksum mismatch'
for key in $ASSET_KEYS; do
    expected=$(asset_expected "$key")
    before=$(asset_before "$key")
    target="$ASSET_DIR/kiddos-bezel-$key.png"
    staged="$STAGE/.kiddos-ui-assets/kiddos-bezel-$key.png"
    backup="$target.pre-ui-update-$ID"
    [ -n "$expected" ] && [ -f "$staged" ] || fail "missing staged bezel asset: $key"
    set -- $(sha256sum "$staged"); [ "$1" = "$expected" ] || fail "staged bezel checksum mismatch: $key"
    if [ "$before" = MISSING ]; then
        [ ! -e "$target" ] || fail "bezel asset changed after preflight: $key"
    else
        set -- $(sha256sum "$target"); [ "$1" = "$before" ] || fail "bezel asset changed after preflight: $key"
    fi
    [ ! -e "$backup" ] || fail "bezel rollback path already exists: $key"
done
while read -r relative expected before; do
    case "/$relative/" in
        *"/../"*|*"/./"*|*"//"*) fail 'unsafe theme bezel relative path' ;;
    esac
    target="$ASSET_DIR/$relative"
    staged="$STAGE/.kiddos-ui-assets/$relative"
    backup="$target.pre-ui-update-$ID"
    [ -n "$expected" ] && [ -f "$staged" ] || fail "missing staged theme bezel: $relative"
    set -- $(sha256sum "$staged"); [ "$1" = "$expected" ] || fail "staged theme bezel checksum mismatch: $relative"
    if [ "$before" = MISSING ]; then
        [ ! -e "$target" ] || fail "theme bezel changed after preflight: $relative"
    else
        set -- $(sha256sum "$target"); [ "$1" = "$before" ] || fail "theme bezel changed after preflight: $relative"
    fi
    [ ! -e "$backup" ] || fail "theme bezel rollback path already exists: $relative"
done < "$THEME_STATE"
set -- $(sha256sum "$UI"); [ "$1" = "$UI_BEFORE" ] || fail 'installed UI changed after preflight'
set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || fail 'hardware service changed after preflight'
if [ "$BADGE_BEFORE" = MISSING ]; then [ ! -e "$BADGE" ] || fail 'badge changed after preflight'; else set -- $(sha256sum "$BADGE"); [ "$1" = "$BADGE_BEFORE" ] || fail 'badge changed after preflight'; fi
if [ "$BEZEL_BEFORE" = MISSING ]; then [ ! -e "$BEZEL" ] || fail 'bezel changed after preflight'; else set -- $(sha256sum "$BEZEL"); [ "$1" = "$BEZEL_BEFORE" ] || fail 'bezel changed after preflight'; fi
if [ "$PLATFORM_ICONS_BEFORE" = MISSING ]; then [ ! -e "$PLATFORM_ICONS" ] || fail 'platform icon sheet changed after preflight'; else set -- $(sha256sum "$PLATFORM_ICONS"); [ "$1" = "$PLATFORM_ICONS_BEFORE" ] || fail 'platform icon sheet changed after preflight'; fi
if [ "$OVERRIDES_BEFORE" = MISSING ]; then [ ! -e "$ACTIVE" ] || fail 'update manifest changed after preflight'; else set -- $(sha256sum "$ACTIVE"); [ "$1" = "$OVERRIDES_BEFORE" ] || fail 'update manifest changed after preflight'; fi
[ ! -e "$UI_BACKUP" ] && [ ! -e "$BADGE_BACKUP" ] && [ ! -e "$BEZEL_BACKUP" ] && [ ! -e "$PLATFORM_ICONS_BACKUP" ] && [ ! -e "$GENERATION" ] || fail 'deployment checkpoint path already exists'
cp -p "$UI" "$UI_BACKUP" || fail 'could not preserve UI rollback copy'
if [ "$BADGE_BEFORE" != MISSING ]; then cp -p "$BADGE" "$BADGE_BACKUP" || fail 'could not preserve badge rollback copy'; fi
if [ "$BEZEL_BEFORE" != MISSING ]; then cp -p "$BEZEL" "$BEZEL_BACKUP" || fail 'could not preserve bezel rollback copy'; fi
if [ "$PLATFORM_ICONS_BEFORE" != MISSING ]; then cp -p "$PLATFORM_ICONS" "$PLATFORM_ICONS_BACKUP" || fail 'could not preserve platform icon rollback copy'; fi
for key in $ASSET_KEYS; do
    before=$(asset_before "$key")
    target="$ASSET_DIR/kiddos-bezel-$key.png"
    backup="$target.pre-ui-update-$ID"
    if [ "$before" != MISSING ]; then
        cp -p "$target" "$backup" || fail "could not preserve bezel rollback copy: $key"
        set -- $(sha256sum "$backup"); [ "$1" = "$before" ] || fail "bezel rollback checksum mismatch: $key"
    fi
done
while read -r relative expected before; do
    if [ "$before" != MISSING ]; then
        target="$ASSET_DIR/$relative"
        backup="$target.pre-ui-update-$ID"
        cp -p "$target" "$backup" || fail "could not preserve theme bezel rollback copy: $relative"
        set -- $(sha256sum "$backup"); [ "$1" = "$before" ] || fail "theme bezel rollback checksum mismatch: $relative"
    fi
done < "$THEME_STATE"
set -- $(sha256sum "$UI_BACKUP"); [ "$1" = "$UI_BEFORE" ] || fail 'UI rollback checksum mismatch'
if [ "$BADGE_BEFORE" != MISSING ]; then set -- $(sha256sum "$BADGE_BACKUP"); [ "$1" = "$BADGE_BEFORE" ] || fail 'badge rollback checksum mismatch'; fi
if [ "$PLATFORM_ICONS_BEFORE" != MISSING ]; then set -- $(sha256sum "$PLATFORM_ICONS_BACKUP"); [ "$1" = "$PLATFORM_ICONS_BEFORE" ] || fail 'platform icon rollback checksum mismatch'; fi
chmod 755 "$STAGE/.kiddos/kiddos-ui"
chmod 644 "$STAGE/.kiddos-ui-assets/kiddos-home-badge.png" "$STAGE/.kiddos-ui-assets/kiddos-minimal-bezel.png" "$STAGE/.kiddos-ui-assets/platform-icons.png" "$STAGE/.kiddos-ui-assets"/kiddos-bezel-*.png
while read -r relative expected before; do
    chmod 644 "$STAGE/.kiddos-ui-assets/$relative"
done < "$THEME_STATE"
chmod 600 "$CANDIDATE"
sync
mv "$STAGE" "$GENERATION" || fail 'could not finish runtime generation staging'
ASSET_STATE="$GENERATION/.gameplay-bezel-state"
THEME_STATE="$GENERATION/.theme-bezel-state"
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
set -- $(sha256sum "$PLATFORM_ICONS"); [ "$1" = "$PLATFORM_ICONS_EXPECTED" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed platform icon checksum mismatch'; }
for key in $ASSET_KEYS; do
    expected=$(asset_expected "$key")
    target="$ASSET_DIR/kiddos-bezel-$key.png"
    set -- $(sha256sum "$target"); [ "$1" = "$expected" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail "installed bezel checksum mismatch: $key"; }
done
theme_hash_records="$({
    while read -r relative expected before; do
        target="$ASSET_DIR/$relative"
        set -- $(sha256sum "$target")
        [ "$1" = "$expected" ] || exit 1
        printf '%s  %s\n' "$1" "$relative"
    done < "$THEME_STATE"
} )" || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'installed theme bezel checksum mismatch'; }
theme_hash_aggregate=$(printf '%s\n' "$theme_hash_records" | sha256sum | awk '{print $1}')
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
set -- $(sha256sum "$PLATFORM_ICONS"); echo "INSTALLED_PLATFORM_ICONS_SHA256=$1"
echo "INSTALLED_THEME_BEZEL_COUNT=$THEME_ASSET_COUNT"
echo "INSTALLED_THEME_BEZEL_HASHES_SHA256=$theme_hash_aggregate"
for key in $ASSET_KEYS; do
    target="$ASSET_DIR/kiddos-bezel-$key.png"
    set -- $(sha256sum "$target")
    echo "INSTALLED_GAMEPLAY_BEZEL_${key}_SHA256=$1"
    before=$(asset_before "$key")
    if [ "$before" = MISSING ]; then
        echo "ROLLBACK_GAMEPLAY_BEZEL_${key}=ABSENT"
    else
        echo "ROLLBACK_GAMEPLAY_BEZEL_${key}=$target.pre-ui-update-$ID"
    fi
done
set -- $(sha256sum "$HARDWARE"); [ "$1" = "$HARDWARE_BEFORE" ] || { rollback || echo 'CRITICAL=deployment rollback failed' >&2; fail 'preserved hardware service checksum changed'; }; echo "PRESERVED_HARDWARE_SHA256=$1"
set -- $(sha256sum "$ACTIVE"); echo "ACTIVE_UPDATE_MANIFEST_SHA256=$1"
echo "ROLLBACK_UI=$UI_BACKUP"
echo "ROLLBACK_BADGE=$BADGE_BACKUP"
echo "ROLLBACK_BEZEL=$([ "$BEZEL_BEFORE" = MISSING ] && echo ABSENT || echo "$BEZEL_BACKUP")"
echo "ROLLBACK_PLATFORM_ICONS=$([ "$PLATFORM_ICONS_BEFORE" = MISSING ] && echo ABSENT || echo "$PLATFORM_ICONS_BACKUP")"
echo "ROLLBACK_THEME_BEZEL_STATE=$THEME_STATE"
echo "ROLLBACK_UPDATE_MANIFEST=$UPDATE_BACKUP_STATE"
echo 'SERVICES=home,integrity,hardware,connman,ssh active'
echo 'STORAGE=mounted'
df -h /storage /storage/roms
rm -f "$ASSET_STATE"
REMOTE_INSTALL

echo "Blue persistent UI deployment succeeded with active runtime generation $generation_dir."
