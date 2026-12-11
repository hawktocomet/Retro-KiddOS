#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later

from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path
import tempfile
import sys

ROOT = Path(__file__).resolve().parents[3]
BUILDER_PATH = ROOT / "tools/release-image/build-owned-boot.py"
spec = spec_from_file_location("kiddos_owned_boot", BUILDER_PATH)
assert spec and spec.loader
BUILDER = module_from_spec(spec)
sys.modules[spec.name] = BUILDER
spec.loader.exec_module(BUILDER)


def value(path: Path, key: str) -> str | None:
    return BUILDER.retroarch_config_value(path, key)


with tempfile.TemporaryDirectory(prefix="kiddos-retroarch-input-") as name:
    rootfs = Path(name)
    config = rootfs / "usr/config/retroarch/retroarch.cfg"
    config.parent.mkdir(parents=True)
    config.write_text(
        'input_audio_mute = "f9"\n'
        'input_volume_down = "subtract"\n'
        'input_volume_up = "add"\n'
        'network_cmd_enable = "true"\n'
        'joypad_autoconfig_dir = "/tmp/joypads"\n',
        encoding="utf-8",
    )
    for filename in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
        path = rootfs / "etc/retroarch-joypad-autoconfig" / filename
        inherited = [
            'input_b_btn = "0"',
            'input_a_btn = "1"',
            'input_x_btn = "2"',
            'input_y_btn = "3"',
            'input_select_btn = "12"',
            'input_start_btn = "13"',
            'input_r2_btn = "7"',
        ]
        for action in BUILDER.RETROARCH_HOTKEY_ACTIONS:
            for suffix in ("", "_axis", "_btn", "_mbtn"):
                inherited.append(f'input_{action}{suffix} = "2"')
        inherited.append('input_menu_toggle_gamepad_combo = "2"')
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("\n".join(inherited) + "\n", encoding="utf-8")

    BUILDER.patch_retroarch(rootfs)
    assert value(config, "joypad_autoconfig_dir") == "/storage/joypads"
    assert value(config, "video_font_enable") == "false"
    assert value(config, "video_shader_enable") == "true"
    for filename in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
        profile = rootfs / "etc/retroarch-joypad-autoconfig" / filename
        for action in BUILDER.RETROARCH_HOTKEY_ACTIONS:
            for suffix in ("", "_axis", "_btn", "_mbtn"):
                assert value(profile, f"input_{action}{suffix}") == "nul"
        assert value(profile, "input_menu_toggle_gamepad_combo") == "0"
        for key, expected in (
            ("input_b_btn", "0"), ("input_a_btn", "1"),
            ("input_x_btn", "2"), ("input_y_btn", "3"),
            ("input_select_btn", "12"), ("input_start_btn", "13"),
        ):
            assert value(profile, key) == expected
        assert value(profile, "input_r2_btn") == "nul"

print("PASS: factory RetroArch autoconfig disables the exit chord and retains Start/Select")
