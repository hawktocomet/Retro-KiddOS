#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
PROFILE="$ROOT/device/working-ui/retroarch-profiles/GO-Super Gamepad.cfg"
REMAP="$ROOT/device/working-ui/retroarch-profiles/Gambatte.rmp"
SEEDER="$ROOT/tools/release-image/system/kiddos-storage-seed.sh"
BUILDER="$ROOT/tools/release-image/build.sh"

for key in input_r2_btn input_toggle_fast_forward_btn; do
    grep -Fxq "$key = \"nul\"" "$PROFILE"
done
grep -Fxq 'input_player1_btn_x = "14"' "$REMAP"
grep -Fxq 'input_player1_btn_y = "15"' "$REMAP"
grep -Fq 'Gambatte/Gambatte.rmp' "$BUILDER"
grep -Fq 'GO-Super Gamepad.cfg" joypad' "$BUILDER"
grep -Fq 'GO-Super Gamepad_SDL.cfg" joypad' "$BUILDER"
grep -Fq 'seed-gamepad-profile' "$SEEDER"
grep -Fq 'GO-Super Gamepad.cfg' "$SEEDER"
grep -Fq 'GO-Super Gamepad_SDL.cfg' "$SEEDER"
for profile in gb.cfg gbc.cfg; do
    path="$ROOT/device/working-ui/retroarch-profiles/$profile"
    grep -Fxq 'input_remapping_directory = "/storage/.config/kiddos/retroarch/remaps"' "$path"
    grep -Fxq 'input_menu_toggle = "nul"' "$path"
    grep -Fxq 'input_menu_toggle_gamepad_combo = "0"' "$path"
    grep -Fxq 'input_toggle_fast_forward_btn = "nul"' "$path"
    grep -Fxq 'cheat_database_path = "/storage/.config/kiddos/disabled-cheats"' "$path"
    grep -Fxq 'apply_cheats_after_load = "false"' "$path"
    for key in input_cheat_toggle input_cheat_toggle_axis input_cheat_toggle_btn \
        input_cheat_toggle_mbtn input_cheat_index_plus \
        input_cheat_index_plus_axis input_cheat_index_plus_btn \
        input_cheat_index_plus_mbtn input_cheat_index_minus \
        input_cheat_index_minus_axis input_cheat_index_minus_btn \
        input_cheat_index_minus_mbtn; do
        grep -Fxq "$key = \"nul\"" "$path"
    done
    grep -Fxq 'audio_device = "kiddos_guard"' "$path"
    grep -Fxq 'aspect_ratio_index = "23"' "$path"
    grep -Fxq 'custom_viewport_width = "720"' "$path"
    grep -Fxq 'custom_viewport_height = "720"' "$path"
    grep -Fxq 'video_force_aspect = "false"' "$path"
    grep -Fxq 'video_crop_overscan = "false"' "$path"
done

echo 'PASS: hardware isolation, protected Kid Mode, square stretch profiles, Gambatte remap and image seeding are configured'
