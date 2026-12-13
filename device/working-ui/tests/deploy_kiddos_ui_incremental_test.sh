#!/usr/bin/env bash
set -euo pipefail

test_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "$test_dir/.." && pwd)"
deploy_helper="$source_dir/deploy-kiddos-ui-incremental.sh"
source "$deploy_helper"

fail() { echo "FAIL: $*" >&2; exit 1; }

kiddos_deploy_needs_transfer incremental abc abc && fail "matching checksums should skip"
kiddos_deploy_needs_transfer incremental abc def || fail "different checksums should transfer"
kiddos_deploy_needs_transfer incremental abc MISSING || fail "missing remote file should transfer"
kiddos_deploy_needs_transfer full abc abc || fail "full mode should transfer matching files"
[[ "$(kiddos_deploy_chunk_count 23999)" == 0 ]] || fail "sub-24 KB file should remain one SCP"
[[ "$(kiddos_deploy_chunk_count 24000)" == 1 ]] || fail "24 KB file should use one verified chunk"
[[ "$(kiddos_deploy_chunk_count 24001)" == 2 ]] || fail "larger-than-24 KB file should split"
[[ "$(kiddos_deploy_chunk_count 387864)" == 17 ]] || fail "UI binary chunk count changed"
[[ "$(kiddos_deploy_chunk_count 1414313)" == 59 ]] || fail "large assets must use verified chunking"
echo "PASS: checksum planning, full mode, and 24 KB chunk sizing"

grep -Fq 'ControlMaster=auto' "$deploy_helper" || fail "SSH multiplexing is missing"
grep -Fq 'check_file asset_games_png' "$deploy_helper" || fail "individual asset checksums are missing"
grep -Fq 'check_file asset_kiddos-home-badge_png' "$deploy_helper" || fail "Home branding badge is not checksummed"
grep -Fq 'check_file asset_lucide-icons-LICENSE_txt' "$deploy_helper" || fail "Lucide ISC license is not checksummed"
grep -Fq 'Files skipped by SHA-256:' "$deploy_helper" || fail "skip count is not reported"
grep -Fq 'Total duration:' "$deploy_helper" || fail "deployment duration is not reported"
! grep -Fq 'tar -czf' "$deploy_helper" || fail "assets should not be archived before per-file comparison"
echo "PASS: individual asset comparison and deployment reporting"

tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/mockbin"
printf 'mock ui executable\n' > "$tmp/kiddos-ui"
chmod 755 "$tmp/kiddos-ui"

ui_hash="$(sha256sum "$tmp/kiddos-ui" | cut -d ' ' -f 1)"
helper_hash="$(sha256sum "$source_dir/wifi_helper.py" | cut -d ' ' -f 1)"
mpv_hash="$(sha256sum "$source_dir/mpv-input.conf" | cut -d ' ' -f 1)"
gb_hash="$(sha256sum "$source_dir/retroarch-profiles/gb.cfg" | cut -d ' ' -f 1)"
gbc_hash="$(sha256sum "$source_dir/retroarch-profiles/gbc.cfg" | cut -d ' ' -f 1)"
controller_hash="$(sha256sum "$source_dir/retroarch-profiles/GO-Super Gamepad.cfg" | cut -d ' ' -f 1)"
remap_hash="$(sha256sum "$source_dir/retroarch-profiles/Gambatte.rmp" | cut -d ' ' -f 1)"
early_script_hash="$(sha256sum "$source_dir/../../firmware/boot/kiddos-early-start.sh" | cut -d ' ' -f 1)"
early_unit_hash="$(sha256sum "$source_dir/../../firmware/boot/kiddos-early.service" | cut -d ' ' -f 1)"

{
    printf 'ui %s\nhelper %s\nmpv %s\ngb %s\ngbc %s\n' \
        "$ui_hash" "$helper_hash" "$mpv_hash" "$gb_hash" "$gbc_hash"
    printf 'controller %s\nruntime_controller %s\nremap %s\n' \
        "$controller_hash" "$controller_hash" "$remap_hash"
    printf 'early_script %s\nearly_unit %s\n' "$early_script_hash" "$early_unit_hash"
    for pair in \
        "asset_games_png:$source_dir/assets/cc0-icons/games.png" \
        "asset_movies_png:$source_dir/assets/cc0-icons/movies.png" \
        "asset_music_png:$source_dir/assets/cc0-icons/music.png" \
        "asset_tv-shows_png:$source_dir/assets/cc0-icons/tv-shows.png" \
        "asset_retro-kiddos-emblem_png:$source_dir/assets/branding/retro-kiddos-emblem.png" \
        "asset_kiddos-home-badge_png:$source_dir/assets/branding/kiddos-home-badge.png" \
        "asset_settings_png:$source_dir/assets/tabler-icons/settings.png" \
        "asset_lock_png:$source_dir/assets/tabler-icons/lock.png" \
        "asset_arrows-move_png:$source_dir/assets/tabler-icons/arrows-move.png" \
        "asset_circle-letter-a_png:$source_dir/assets/tabler-icons/circle-letter-a.png" \
        "asset_LICENSE:$source_dir/assets/tabler-icons/LICENSE" \
        "asset_lucide-icons-LICENSE_txt:$source_dir/assets/lucide-icons/LICENSE" \
        "cheat_0:$source_dir/cheat-data/Nintendo - Game Boy/Captain America and the Avengers (USA).cht" \
        "cheat_1:$source_dir/cheat-data/Nintendo - Game Boy/Choplifter II - Rescue _ Survive (USA).cht" \
        "cheat_2:$source_dir/cheat-data/Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht" \
        "cheat_3:$source_dir/cheat-data/Nintendo - Game Boy/Teenage Mutant Ninja Turtles - Fall of the Foot Clan (USA).cht" \
        "cheat_4:$source_dir/cheat-data/Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht" \
        "cheat_5:$source_dir/cheat-data/Nintendo - Game Boy Color/Microsoft - The 6 in 1 Puzzle Collection Entertainment Pack (USA).cht" \
        "cheat_notice:$source_dir/cheat-data/NOTICE.md" \
        "cheat_license:$source_dir/cheat-data/LICENSE"; do
        id="${pair%%:*}"
        path="${pair#*:}"
        printf '%s %s\n' "$id" "$(sha256sum "$path" | cut -d ' ' -f 1)"
    done
} > "$tmp/hashes"

cat > "$tmp/mockbin/ssh" <<'MOCK_SSH'
#!/usr/bin/env bash
for ((i=1; i<=$#; ++i)); do
    if [[ "${!i}" == "-O" ]]; then
        next=$((i + 1))
        [[ "${!next}" == "exit" ]] && exit 0
    fi
done
printf '%s\n' called >> "$MOCK_SSH_LOG"
cat >/dev/null
cat "$MOCK_HASHES"
MOCK_SSH
cat > "$tmp/mockbin/scp" <<'MOCK_SCP'
#!/usr/bin/env bash
printf '%s\n' called >> "$MOCK_SCP_LOG"
exit 0
MOCK_SCP
chmod +x "$tmp/mockbin/ssh" "$tmp/mockbin/scp"

output="$(PATH="$tmp/mockbin:$PATH" \
    MOCK_SSH_LOG="$tmp/ssh.log" \
    MOCK_SCP_LOG="$tmp/scp.log" \
    MOCK_HASHES="$tmp/hashes" \
    KIDDOS_DEVICE=mock@device \
    KIDDOS_UI_BINARY="$tmp/kiddos-ui" \
    bash "$deploy_helper" incremental)"
printf '%s\n' "$output"
grep -Fq 'No changes detected; KiddOS services were not restarted.' <<< "$output" || fail "no-op plan did not exit cleanly"
grep -Fq 'Transferred payload bytes: 0' <<< "$output" || fail "no-op plan reported a transfer"
grep -Fq 'Files skipped by SHA-256: 30' <<< "$output" || fail "no-op plan did not skip all managed files"
[[ ! -e "$tmp/scp.log" ]] || fail "no-op plan unexpectedly used SCP"
[[ ! -e "$tmp/systemctl.log" ]] || fail "no-op plan unexpectedly restarted a service"
[[ "$(wc -l < "$tmp/ssh.log")" == 1 ]] || fail "checksum snapshot should use one SSH operation"
echo "PASS: unchanged deployment uses one checksum SSH call and performs no transfer or restart"

sed -E 's/^remap .*/remap device-specific-remap/' "$tmp/hashes" \
    > "$tmp/hashes-preserved"
rm -f "$tmp/ssh.log" "$tmp/scp.log"
output="$(PATH="$tmp/mockbin:$PATH" \
    MOCK_SSH_LOG="$tmp/ssh.log" \
    MOCK_SCP_LOG="$tmp/scp.log" \
    MOCK_HASHES="$tmp/hashes-preserved" \
    KIDDOS_DEVICE=mock@device \
    KIDDOS_UI_BINARY="$tmp/kiddos-ui" \
    KIDDOS_PRESERVE_GAMBATTE_REMAP=1 \
    bash "$deploy_helper" incremental)"
printf '%s\n' "$output"
grep -Fq 'Gambatte remap: preserving device copy (device-specific-remap); not transferring.' <<< "$output" || fail "preservation mode did not report the device remap"
grep -Fq 'Files skipped by SHA-256: 29' <<< "$output" || fail "preservation mode did not exclude the device remap from source comparison"
[[ ! -e "$tmp/scp.log" ]] || fail "preservation-mode no-op unexpectedly transferred files"
[[ "$(wc -l < "$tmp/ssh.log")" == 1 ]] || fail "preservation-mode no-op should use only the initial checksum snapshot"
echo "PASS: device-specific Gambatte remap remains untouched in preservation mode"
