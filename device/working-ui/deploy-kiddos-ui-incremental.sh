#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet

kiddos_deploy_needs_transfer() {
    local mode="$1" local_hash="$2" remote_hash="$3"
    [[ "$mode" == "full" || "$local_hash" != "$remote_hash" ]]
}

kiddos_deploy_chunk_count() {
    local bytes="$1" chunk_size="${2:-24000}"
    if (( bytes < chunk_size )); then
        printf '0\n'
    else
        printf '%s\n' "$(((bytes + chunk_size - 1) / chunk_size))"
    fi
}

deploy_kiddos_incremental() (
    set -euo pipefail

    local mode="${1:-incremental}"
    if [[ "$mode" != "incremental" && "$mode" != "full" ]]; then
        echo "ERROR: expected incremental or full deployment mode" >&2
        exit 2
    fi
    local preserve_gambatte_remap="${KIDDOS_PRESERVE_GAMBATTE_REMAP:-0}"
    if [[ "$preserve_gambatte_remap" != 0 &&
          "$preserve_gambatte_remap" != 1 ]]; then
        echo "ERROR: KIDDOS_PRESERVE_GAMBATTE_REMAP must be 0 or 1." >&2
        exit 2
    fi

    local script_dir project_root local_binary remote remote_dir work
    local deploy_id control_path remote_hash_output manifest
    local skipped_files=0 changed_files=0 transferred_bytes=0 scp_operations=0
    local chunk_count=0 id source target mode_bits stage backup expected_hash
    local remote_hash transfer_id size chunks chunk
    local asset source_path
    local started_at="$SECONDS"
    local -a ssh_options
    local -a file_ids transfer_ids
    local -A local_paths remote_targets file_modes transfer_sources
    local -A transfer_for_id local_hashes remote_hashes queued_transfers
    local -A expected_hashes stage_paths changed_by_id

    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
    project_root="$(cd "$script_dir/../.." && pwd)"
    remote="${KIDDOS_DEVICE:-}"
    if [[ -z "$remote" ]]; then
        echo "ERROR: Set KIDDOS_DEVICE to the authorized root@device target before deployment." >&2
        exit 2
    fi
    remote_dir="/tmp/kiddos-deploy-stage"
    local_binary="${KIDDOS_UI_BINARY:-$project_root/../Build-Workspace/build/arm64/kiddos-ui}"
    work="$(mktemp -d)"
    deploy_id="$(date +%Y%m%d-%H%M%S)-$$"
    control_path="$work/ssh-%C"
    ssh_options=(-o ControlMaster=auto -o ControlPersist=90 -o "ControlPath=$control_path" -o ConnectTimeout=10)

    cleanup() {
        ssh "${ssh_options[@]}" -O exit "$remote" >/dev/null 2>&1 || true
        rm -rf -- "$work"
    }
    trap cleanup EXIT

    ssh_device() { ssh "${ssh_options[@]}" "$remote" "$@"; }
    scp_device() { scp "${ssh_options[@]}" -q "$@"; }

    local_paths[ui]="$local_binary"
    remote_targets[ui]="/storage/roms/.kiddos/kiddos-ui"
    file_modes[ui]=755
    transfer_for_id[ui]=ui

    local_paths[helper]="$script_dir/wifi_helper.py"
    remote_targets[helper]="/storage/roms/.kiddos/wifi_helper.py"
    file_modes[helper]=755
    transfer_for_id[helper]=helper

    local_paths[mpv]="$script_dir/mpv-input.conf"
    remote_targets[mpv]="/storage/.config/kiddos/mpv-input.conf"
    file_modes[mpv]=600
    transfer_for_id[mpv]=mpv

    local_paths[gb]="$script_dir/retroarch-profiles/gb.cfg"
    remote_targets[gb]="/storage/.config/kiddos/retroarch/gb.cfg"
    file_modes[gb]=600
    transfer_for_id[gb]=gb

    local_paths[gbc]="$script_dir/retroarch-profiles/gbc.cfg"
    remote_targets[gbc]="/storage/.config/kiddos/retroarch/gbc.cfg"
    file_modes[gbc]=600
    transfer_for_id[gbc]=gbc

    local_paths[controller]="$script_dir/retroarch-profiles/GO-Super Gamepad.cfg"
    remote_targets[controller]="/storage/joypads/GO-Super Gamepad.cfg"
    file_modes[controller]=600
    transfer_for_id[controller]=controller

    local_paths[runtime_controller]="${local_paths[controller]}"
    remote_targets[runtime_controller]="/tmp/joypads/GO-Super Gamepad.cfg"
    file_modes[runtime_controller]=600
    transfer_for_id[runtime_controller]=controller

    local_paths[remap]="$script_dir/retroarch-profiles/Gambatte.rmp"
    remote_targets[remap]="/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp"
    file_modes[remap]=644
    transfer_for_id[remap]=remap

    local_paths[early_script]="$project_root/firmware/boot/kiddos-early-start.sh"
    remote_targets[early_script]="/storage/.config/kiddos-early-start.sh"
    file_modes[early_script]=755
    transfer_for_id[early_script]=early_script

    local_paths[early_unit]="$project_root/firmware/boot/kiddos-early.service"
    remote_targets[early_unit]="/storage/.config/system.d/kiddos-early.service"
    file_modes[early_unit]=644
    transfer_for_id[early_unit]=early_unit

    local_paths[cheat_0]="$script_dir/cheat-data/Nintendo - Game Boy/Captain America and the Avengers (USA).cht"
    remote_targets[cheat_0]="/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Captain America and the Avengers (USA).cht"
    file_modes[cheat_0]=644
    transfer_for_id[cheat_0]=cheat_0
    local_paths[cheat_1]="$script_dir/cheat-data/Nintendo - Game Boy/Choplifter II - Rescue _ Survive (USA).cht"
    remote_targets[cheat_1]="/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Choplifter II - Rescue _ Survive (USA).cht"
    file_modes[cheat_1]=644
    transfer_for_id[cheat_1]=cheat_1
    local_paths[cheat_2]="$script_dir/cheat-data/Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht"
    remote_targets[cheat_2]="/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht"
    file_modes[cheat_2]=644
    transfer_for_id[cheat_2]=cheat_2
    local_paths[cheat_3]="$script_dir/cheat-data/Nintendo - Game Boy/Teenage Mutant Ninja Turtles - Fall of the Foot Clan (USA).cht"
    remote_targets[cheat_3]="/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Teenage Mutant Ninja Turtles - Fall of the Foot Clan (USA).cht"
    file_modes[cheat_3]=644
    transfer_for_id[cheat_3]=cheat_3
    local_paths[cheat_4]="$script_dir/cheat-data/Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht"
    remote_targets[cheat_4]="/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht"
    file_modes[cheat_4]=644
    transfer_for_id[cheat_4]=cheat_4
    local_paths[cheat_5]="$script_dir/cheat-data/Nintendo - Game Boy Color/Microsoft - The 6 in 1 Puzzle Collection Entertainment Pack (USA).cht"
    remote_targets[cheat_5]="/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy Color/Microsoft - The 6 in 1 Puzzle Collection Entertainment Pack (USA).cht"
    file_modes[cheat_5]=644
    transfer_for_id[cheat_5]=cheat_5
    local_paths[cheat_notice]="$script_dir/cheat-data/NOTICE.md"
    remote_targets[cheat_notice]="/storage/roms/.kiddos/cheat-data/NOTICE.md"
    file_modes[cheat_notice]=644
    transfer_for_id[cheat_notice]=cheat_notice
    local_paths[cheat_license]="$script_dir/cheat-data/LICENSE"
    remote_targets[cheat_license]="/storage/roms/.kiddos/cheat-data/LICENSE"
    file_modes[cheat_license]=644
    transfer_for_id[cheat_license]=cheat_license

    file_ids=(ui helper mpv gb gbc controller)
    if [[ "$preserve_gambatte_remap" != 1 ]]; then
        file_ids+=(remap)
    fi
    file_ids+=(early_script early_unit cheat_0 cheat_1 cheat_2 cheat_3 cheat_4 cheat_5 cheat_notice cheat_license)
    for id in "${file_ids[@]}"; do
        [[ -f "${local_paths[$id]}" ]] || {
            echo "ERROR: missing deployment input: ${local_paths[$id]}" >&2
            exit 1
        }
    done
    [[ -x "$local_binary" ]] || {
        echo "ERROR: UI build is not executable: $local_binary" >&2
        exit 1
    }
    sh -n "${local_paths[early_script]}"

    local -a asset_names asset_sources
    asset_names=(games.png movies.png music.png tv-shows.png retro-kiddos-emblem.png kiddos-home-badge.png settings.png lock.png arrows-move.png circle-letter-a.png LICENSE lucide-icons-LICENSE.txt)
    asset_sources=(
        "$script_dir/assets/cc0-icons/games.png"
        "$script_dir/assets/cc0-icons/movies.png"
        "$script_dir/assets/cc0-icons/music.png"
        "$script_dir/assets/cc0-icons/tv-shows.png"
        "$script_dir/assets/branding/retro-kiddos-emblem.png"
        "$script_dir/assets/branding/kiddos-home-badge.png"
        "$script_dir/assets/tabler-icons/settings.png"
        "$script_dir/assets/tabler-icons/lock.png"
        "$script_dir/assets/tabler-icons/arrows-move.png"
        "$script_dir/assets/tabler-icons/circle-letter-a.png"
        "$script_dir/assets/tabler-icons/LICENSE"
        "$script_dir/assets/lucide-icons/LICENSE"
    )
    for i in "${!asset_names[@]}"; do
        id="asset_${asset_names[$i]//./_}"
        local_paths[$id]="${asset_sources[$i]}"
        remote_targets[$id]="/storage/roms/.kiddos-ui-assets/${asset_names[$i]}"
        file_modes[$id]=644
        transfer_for_id[$id]="$id"
        [[ -f "${local_paths[$id]}" ]] || {
            echo "ERROR: missing UI asset: ${local_paths[$id]}" >&2
            exit 1
        }
    done

    for command_name in ssh scp split sha256sum file mktemp; do
        command -v "$command_name" >/dev/null 2>&1 || {
            echo "ERROR: required command not found: $command_name" >&2
            exit 1
        }
    done

    echo "===== DEVICE FILE CHECKSUM SNAPSHOT ====="
    remote_hash_output="$(ssh_device sh -s <<'REMOTE_HASHES'
check_file() {
    id="$1"
    path="$2"
    if [ -f "$path" ]; then
        set -- $(sha256sum "$path") || exit 1
        printf '%s %s\n' "$id" "$1"
    else
        printf '%s MISSING\n' "$id"
    fi
}
check_file ui /storage/roms/.kiddos/kiddos-ui
check_file helper /storage/roms/.kiddos/wifi_helper.py
check_file mpv /storage/.config/kiddos/mpv-input.conf
check_file gb /storage/.config/kiddos/retroarch/gb.cfg
check_file gbc /storage/.config/kiddos/retroarch/gbc.cfg
check_file controller '/storage/joypads/GO-Super Gamepad.cfg'
if [ -d /tmp/joypads ]; then
    check_file runtime_controller '/tmp/joypads/GO-Super Gamepad.cfg'
else
    printf 'runtime_controller NOT_APPLICABLE\n'
fi
check_file remap /storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp
check_file early_script /storage/.config/kiddos-early-start.sh
check_file early_unit /storage/.config/system.d/kiddos-early.service
check_file cheat_0 "/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Captain America and the Avengers (USA).cht"
check_file cheat_1 "/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Choplifter II - Rescue _ Survive (USA).cht"
check_file cheat_2 "/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht"
check_file cheat_3 "/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy/Teenage Mutant Ninja Turtles - Fall of the Foot Clan (USA).cht"
check_file cheat_4 "/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht"
check_file cheat_5 "/storage/roms/.kiddos/cheat-data/Nintendo - Game Boy Color/Microsoft - The 6 in 1 Puzzle Collection Entertainment Pack (USA).cht"
check_file cheat_notice /storage/roms/.kiddos/cheat-data/NOTICE.md
check_file cheat_license /storage/roms/.kiddos/cheat-data/LICENSE
check_file asset_games_png /storage/roms/.kiddos-ui-assets/games.png
check_file asset_movies_png /storage/roms/.kiddos-ui-assets/movies.png
check_file asset_music_png /storage/roms/.kiddos-ui-assets/music.png
check_file asset_tv-shows_png /storage/roms/.kiddos-ui-assets/tv-shows.png
check_file asset_retro-kiddos-emblem_png /storage/roms/.kiddos-ui-assets/retro-kiddos-emblem.png
check_file asset_kiddos-home-badge_png /storage/roms/.kiddos-ui-assets/kiddos-home-badge.png
check_file asset_settings_png /storage/roms/.kiddos-ui-assets/settings.png
check_file asset_lock_png /storage/roms/.kiddos-ui-assets/lock.png
check_file asset_arrows-move_png /storage/roms/.kiddos-ui-assets/arrows-move.png
check_file asset_circle-letter-a_png /storage/roms/.kiddos-ui-assets/circle-letter-a.png
check_file asset_LICENSE /storage/roms/.kiddos-ui-assets/LICENSE
check_file asset_lucide-icons-LICENSE_txt /storage/roms/.kiddos-ui-assets/lucide-icons-LICENSE.txt
REMOTE_HASHES
)"
    while read -r id remote_hash; do
        [[ -n "$id" ]] && remote_hashes[$id]="$remote_hash"
    done <<< "$remote_hash_output"

    manifest=""
    file_ids+=(runtime_controller)
    for i in "${!asset_names[@]}"; do
        file_ids+=("asset_${asset_names[$i]//./_}")
    done

    for id in "${file_ids[@]}"; do
        if [[ "$id" == runtime_controller &&
              "${remote_hashes[$id]:-NOT_APPLICABLE}" == NOT_APPLICABLE ]]; then
            continue
        fi
        source="${local_paths[$id]}"
        target="${remote_targets[$id]}"
        mode_bits="${file_modes[$id]}"
        transfer_id="${transfer_for_id[$id]}"
        expected_hash="$(sha256sum "$source" | cut -d ' ' -f 1)"
        local_hashes[$id]="$expected_hash"
        remote_hash="${remote_hashes[$id]:-MISSING}"

        if kiddos_deploy_needs_transfer "$mode" "$expected_hash" "$remote_hash"; then
            stage="$remote_dir/$transfer_id.new"
            backup="$target.pre-deploy-$deploy_id"
            size="$(stat -c '%s' "$source")"
            chunks="$(kiddos_deploy_chunk_count "$size")"
            if (( chunks > 0 )); then chunk_count=$((chunk_count + chunks)); fi
            manifest+="file|$id|$target|$stage|$backup|$expected_hash|$mode_bits|$([[ $chunks -gt 0 ]] && echo 1 || echo 0)|$transfer_id"$'\n'
            changed_by_id[$id]=1
            changed_files=$((changed_files + 1))
            stage_paths[$transfer_id]="$stage"
            transfer_sources[$transfer_id]="$source"
            if [[ -z "${queued_transfers[$transfer_id]:-}" ]]; then
                transfer_ids+=("$transfer_id")
                queued_transfers[$transfer_id]=1
            fi
        else
            skipped_files=$((skipped_files + 1))
        fi
    done

    echo "Mode: $mode"
    echo "Files to install: $changed_files"
    echo "Files skipped by SHA-256: $skipped_files"
    if [[ "$preserve_gambatte_remap" == 1 ]]; then
        echo "Gambatte remap: preserving device copy (${remote_hashes[remap]:-MISSING}); not transferring."
    fi
    if (( changed_files == 0 )); then
        echo "No changes detected; KiddOS services were not restarted."
        echo "Transferred payload bytes: 0"
        echo "SCP operations: 0"
        echo "Total duration: ${SECONDS}s"
        exit 0
    fi

    file "$local_binary"
    echo "Device: $remote"
    echo "Preparing changed-file staging paths."
    {
        printf "mkdir -p '%s/parts'\n" "$remote_dir"
        for transfer_id in "${transfer_ids[@]}"; do
            stage="${stage_paths[$transfer_id]}"
            printf "rm -f '%s' '%s'/parts/chunk-%s-*\n" \
                "$stage" "$remote_dir" "$transfer_id"
        done
    } | ssh_device sh -s

    for transfer_id in "${transfer_ids[@]}"; do
        source="${transfer_sources[$transfer_id]}"
        stage="${stage_paths[$transfer_id]}"
        size="$(stat -c '%s' "$source")"
        transferred_bytes=$((transferred_bytes + size))
        chunks="$(kiddos_deploy_chunk_count "$size")"
        if (( chunks > 0 )); then
            local_chunk_prefix="$work/chunk-$transfer_id-"
            split -b 24000 -d -a 3 "$source" "$local_chunk_prefix"
            for chunk in "$local_chunk_prefix"*; do
                echo "Sending changed $transfer_id chunk $(basename "$chunk")..."
                scp_device "$chunk" "$remote:$remote_dir/parts/"
                scp_operations=$((scp_operations + 1))
            done
        else
            echo "Sending changed file $transfer_id..."
            scp_device "$source" "$remote:$stage"
            scp_operations=$((scp_operations + 1))
        fi
    done

    {
        cat <<'REMOTE_INSTALL_HEADER'
REMOTE_DIR=/tmp/kiddos-deploy-stage
DEPLOY_ID="$1"
PRESERVE_GAMBATTE_REMAP="$2"
REMAP_BEFORE="$3"
MANIFEST="$REMOTE_DIR/manifest-$DEPLOY_ID.tsv"
REMOTE_INSTALL_HEADER
        printf "cat > '%s' <<'KIDDOS_DEPLOY_MANIFEST'\n" "$remote_dir/manifest-$deploy_id.tsv"
        printf '%s' "$manifest"
        printf 'KIDDOS_DEPLOY_MANIFEST\n'
        cat <<'REMOTE_INSTALL_BODY'

fail() {
    echo "ERROR: $*" >&2
    exit 1
}

has_early_files=0
while IFS='|' read -r kind id target stage backup expected mode chunked transfer_id; do
    [ "$kind" = file ] || continue
    if [ "$chunked" = 1 ]; then
        set -- "$REMOTE_DIR"/parts/chunk-"$transfer_id"-*
        [ -e "$1" ] || fail "missing chunks for $id"
        cat "$@" > "$stage" || fail "cannot assemble $id"
        chmod 644 "$stage" || fail "cannot set stage permissions for $id"
    fi
    [ -f "$stage" ] || fail "staged file missing for $id"
    actual="$(sha256sum "$stage" | cut -d ' ' -f 1)" || fail "cannot checksum $id"
    [ "$actual" = "$expected" ] || fail "staged checksum mismatch for $id"
    if [ "$id" = early_script ]; then
        sh -n "$stage" || fail "early-start shell syntax check failed"
        has_early_files=1
    elif [ "$id" = early_unit ]; then
        has_early_files=1
    fi
    [ ! -e "$backup" ] || fail "rollback backup path already exists: $backup"
done < "$MANIFEST"

while IFS='|' read -r kind id target stage backup expected mode chunked transfer_id; do
    [ "$kind" = file ] || continue
    parent="${target%/*}"
    mkdir -p "$parent" || fail "cannot create target directory for $id"
    if [ -e "$target" ]; then
        cp -p "$target" "$backup" || fail "cannot back up $target"
    fi
done < "$MANIFEST"

rollback() {
    echo "Attempting automatic rollback..." >&2
    systemctl stop kiddos-ui.service >/dev/null 2>&1 || true
    rollback_failed=0
    while IFS='|' read -r kind id target stage backup expected mode chunked transfer_id; do
        [ "$kind" = file ] || continue
        restore_tmp="$target.rollback-$DEPLOY_ID"
        if [ -e "$backup" ]; then
            if cp -p "$backup" "$restore_tmp" && mv -f "$restore_tmp" "$target"; then
                :
            else
                echo "CRITICAL: could not restore $target" >&2
                rollback_failed=1
            fi
        else
            rm -f "$target" || rollback_failed=1
        fi
    done < "$MANIFEST"
    if [ "$has_early_files" -eq 1 ]; then
        systemctl daemon-reload || rollback_failed=1
    fi
    if systemd-run --quiet --no-block --service-type=exec \
        --unit=kiddos-ui --property=Restart=on-failure \
        --property=RestartSec=2 --setenv=HOME=/storage \
        /storage/roms/.kiddos/kiddos-ui; then
        sleep 4
        systemctl is-active --quiet kiddos-ui.service || rollback_failed=1
    else
        rollback_failed=1
    fi
    [ "$rollback_failed" -eq 0 ] && echo "ROLLBACK SUCCESS: previous changed files restored." >&2
    return "$rollback_failed"
}

systemctl stop kiddos-ui.service || fail "could not stop KiddOS service"
if systemctl is-active --quiet kiddos-ui.service; then
    fail "KiddOS service remained active after stop"
fi

install_changed_file() {
    stage="$1"
    target="$2"
    mode="$3"
    tmp="$target.new-$DEPLOY_ID"
    rm -f "$tmp"
    if ! cp -p "$stage" "$tmp" || ! chmod "$mode" "$tmp" || ! mv -f "$tmp" "$target"; then
        rm -f "$tmp"
        return 1
    fi
}

while IFS='|' read -r kind id target stage backup expected mode chunked transfer_id; do
    [ "$kind" = file ] || continue
    if ! install_changed_file "$stage" "$target" "$mode"; then
        echo "ERROR: failed installing $target" >&2
        rollback
        exit 1
    fi
done < "$MANIFEST"

while IFS='|' read -r kind id target stage backup expected mode chunked transfer_id; do
    [ "$kind" = file ] || continue
    actual="$(sha256sum "$target" | cut -d ' ' -f 1)" || {
        echo "ERROR: cannot verify installed $target" >&2
        rollback
        exit 1
    }
    if [ "$actual" != "$expected" ]; then
        echo "ERROR: installed checksum mismatch for $target" >&2
        rollback
        exit 1
    fi
done < "$MANIFEST"

if [ "$has_early_files" -eq 1 ] && ! systemctl daemon-reload; then
    echo "ERROR: systemd daemon-reload failed" >&2
    rollback
    exit 1
fi

if ! systemd-run --quiet --no-block --service-type=exec \
    --unit=kiddos-ui --property=Restart=on-failure \
    --property=RestartSec=2 --setenv=HOME=/storage \
    /storage/roms/.kiddos/kiddos-ui; then
    echo "ERROR: could not launch KiddOS after deployment" >&2
    rollback
    exit 1
fi
sleep 4
if ! systemctl is-active --quiet kiddos-ui.service; then
    echo "ERROR: deployed KiddOS service is not active" >&2
    rollback
    exit 1
fi

if [ "$PRESERVE_GAMBATTE_REMAP" = 1 ]; then
    REMAP_TARGET=/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp
    if [ -f "$REMAP_TARGET" ]; then
        REMAP_AFTER=$(sha256sum "$REMAP_TARGET" | cut -d ' ' -f 1)
    else
        REMAP_AFTER=MISSING
    fi
    if [ "$REMAP_AFTER" != "$REMAP_BEFORE" ]; then
        echo "ERROR: Gambatte remap changed during deployment (before=$REMAP_BEFORE after=$REMAP_AFTER)." >&2
        rollback
        exit 1
    fi
    echo "Verified unchanged Gambatte remap: $REMAP_AFTER"
fi

while IFS='|' read -r kind id target stage backup expected mode chunked transfer_id; do
    [ "$kind" = file ] || continue
    rm -f "$stage"
    [ "$chunked" = 1 ] && rm -f "$REMOTE_DIR"/parts/chunk-"$transfer_id"-*
done < "$MANIFEST"
rm -f "$MANIFEST"
printf 'DEPLOYMENT SUCCESS\n'
REMOTE_INSTALL_BODY
    } | ssh_device sh -s -- "$deploy_id" "$preserve_gambatte_remap" \
        "${remote_hashes[remap]:-MISSING}"

    echo ""
    echo "Incremental deployment succeeded."
    printf 'Transferred payload bytes: %s\n' "$transferred_bytes"
    printf 'SCP operations: %s (%s chunks)\n' "$scp_operations" "$chunk_count"
    printf 'Changed target files installed: %s\n' "$changed_files"
    printf 'Files skipped by SHA-256: %s\n' "$skipped_files"
    printf 'Total duration: %ss\n' "$((SECONDS - started_at))"
    echo "Rollback backup paths (a copy exists only when the target existed before deployment):"
    for id in "${file_ids[@]}"; do
        if [[ "${changed_by_id[$id]:-}" == 1 ]]; then
            printf '  %s -> %s.pre-deploy-%s\n' \
                "$id" "${remote_targets[$id]}" "$deploy_id"
        fi
    done
)

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    deploy_kiddos_incremental "${1:-incremental}"
fi
