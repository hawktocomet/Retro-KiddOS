#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
PROFILE="$ROOT/device/working-ui/retroarch-profiles/GO-Super Gamepad.cfg"
REMAP="$ROOT/device/working-ui/retroarch-profiles/Gambatte.rmp"
BUILDER="$ROOT/tools/release-image/build-owned-boot.py"

for key in input_r2_btn input_toggle_fast_forward_btn; do
    grep -Fxq "$key = \"nul\"" "$PROFILE"
done
grep -Fxq 'input_enable_hotkey_btn = "nul"' "$PROFILE"
grep -Fxq 'input_exit_emulator_btn = "nul"' "$PROFILE"
grep -Fxq 'input_pause_toggle_btn = "nul"' "$PROFILE"
grep -Fxq 'input_select_btn = "12"' "$PROFILE"
grep -Fxq 'input_start_btn = "13"' "$PROFILE"
grep -Fxq 'input_x_btn = "2"' "$PROFILE"
grep -Fxq 'input_player1_btn_x = "14"' "$REMAP"
grep -Fxq 'input_player1_btn_y = "15"' "$REMAP"
for profile in gb.cfg gbc.cfg; do
    path="$ROOT/device/working-ui/retroarch-profiles/$profile"
    grep -Fxq 'input_remapping_directory = "/storage/.config/kiddos/retroarch/remaps"' "$path"
    grep -Fxq 'input_menu_toggle = "nul"' "$path"
    grep -Fxq 'input_menu_toggle_gamepad_combo = "0"' "$path"
    for key in input_exit_emulator input_exit_emulator_axis \
        input_exit_emulator_btn input_exit_emulator_mbtn; do
        grep -Fxq "$key = \"nul\"" "$path"
    done
    grep -Fxq 'input_toggle_fast_forward_btn = "nul"' "$path"
    grep -Fxq 'cheat_database_path = "/storage/.config/kiddos/disabled-cheats"' "$path"
    grep -Fxq 'audio_device = "kiddos_guard"' "$path"
    grep -Fxq 'aspect_ratio_index = "23"' "$path"
    grep -Fxq 'custom_viewport_width = "720"' "$path"
    grep -Fxq 'custom_viewport_height = "720"' "$path"
done

! grep -R -Fq 'Start+Select' "$ROOT/device/working-ui/services"
! grep -R -Fq 'START+SEL' "$ROOT/device/working-ui/services"
! grep -R -Fq 'input_exit_emulator_btn = "13"' \
    "$ROOT/device/working-ui/retroarch-profiles"

grep -Fq '"GO-Super Gamepad.cfg"' "$BUILDER"
grep -Fq '"GO-Super Gamepad_SDL.cfg"' "$BUILDER"
grep -Fq 'storage / "joypads" / name' "$BUILDER"
grep -Fq 'disable_retroarch_native_hotkeys(profile)' "$BUILDER"
grep -Fq 'RETROARCH_HOTKEY_ACTIONS' "$BUILDER"
grep -Fq 'input_menu_toggle_gamepad_combo' "$BUILDER"
grep -Fq 'validate_effective_gb_presentation(storage)' "$BUILDER"
grep -Fq 'input_select_btn' "$BUILDER"
grep -Fq 'input_start_btn' "$BUILDER"
grep -Fq 'storage / ".config/kiddos/retroarch/remaps/Gambatte"' "$BUILDER"
! grep -Fq 'kiddos-storage-seed.py' "$BUILDER"

printf 'PASS: accepted RetroArch mappings are prebuilt offline with no first-boot seeder\n'
