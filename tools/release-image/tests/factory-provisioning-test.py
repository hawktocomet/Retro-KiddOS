#!/usr/bin/env python3
"""Regression checks for the offline, fully initialized KiddOS factory image."""

from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import shutil
import stat
import tempfile
import tarfile

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools/release-image/build-owned-boot.py"
SPEC = importlib.util.spec_from_file_location("kiddos_factory_builder", SCRIPT)
assert SPEC and SPEC.loader
BUILDER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILDER)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def storage_default_test() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-storage-contract-") as temporary:
        storage = Path(temporary)
        config = storage / ".config/kiddos"
        config.mkdir(parents=True)
        (config / "wifi-enabled.conf").write_text("wifi-enabled=0\n")
        (config / "slots.conf").write_text("KIDDOS_SLOTS_V1\n" + '""\n' * 16)
        (config / "experience.conf").write_text(
            "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n"
        )
        (config / "home-timezone.conf").write_text("America/New_York\n")
        (config / "audio.conf").write_text("version=1\n")
        (config / "brightness-limit.conf").write_text("version=1\n")
        progress_states = config / "game-progress/states"
        progress_states.mkdir(parents=True)
        retroarch = storage / ".config/retroarch/retroarch.cfg"
        retroarch.parent.mkdir(parents=True)
        retroarch.write_text(
            'savestate_directory = "/storage/.config/kiddos/game-progress/states"\n'
            'sort_savestates_enable = "true"\n'
            'video_font_enable = "false"\n'
            'video_shader_enable = "true"\n'
        )
        (storage / ".config/retroarch/retroarch-core-options.cfg").write_text(
            'gambatte_gb_colorization = "GBC"\n'
        )
        gambatte_override = (
            storage / ".config/retroarch/config/Gambatte/Gambatte.opt"
        )
        gambatte_override.parent.mkdir(parents=True)
        gambatte_override.write_text(
            'gambatte_gb_colorization = "GBC"\n'
        )
        profiles = storage / ".config/kiddos/retroarch"
        profiles.mkdir(parents=True)
        for name in ("gb.cfg", "gbc.cfg", "handheld-lcd.glslp"):
            shutil.copyfile(ROOT / "device/working-ui/retroarch-profiles" / name,
                            profiles / name)
        joypads = storage / "joypads"
        joypads.mkdir()
        for name in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
            keys = [
                f'input_{action}{suffix} = "nul"'
                for action in BUILDER.RETROARCH_HOTKEY_ACTIONS
                for suffix in ("", "_axis", "_btn", "_mbtn")
            ]
            keys.append('input_menu_toggle_gamepad_combo = "0"')
            keys.extend([
                'input_b_btn = "0"', 'input_a_btn = "1"',
                'input_x_btn = "2"', 'input_y_btn = "3"',
                'input_select_btn = "12"', 'input_start_btn = "13"',
            ])
            (joypads / name).write_text("\n".join(keys) + "\n")
        (config / "wifi-enabled.conf").chmod(0o600)
        (config / "home-timezone.conf").chmod(0o600)
        cache = storage / ".cache"
        (cache / "ssh").mkdir(parents=True)
        (cache / "kernel-overlays").mkdir()
        (cache / "shadow").touch()
        diagnostics = storage / ".kiddos-diagnostics"
        diagnostics.mkdir(mode=0o700)
        (storage / "roms").mkdir()
        wireless = storage / ".config/rpp-wireless-persist"
        wireless.mkdir()
        (wireless / "desired").write_text("aircrack\n")
        BUILDER.verify_storage_defaults(storage)
        (storage / ".please_resize_me").touch()
        try:
            BUILDER.verify_storage_defaults(storage)
        except ValueError as error:
            require("resize/configuration markers" in str(error), "unexpected marker rejection")
        else:
            raise AssertionError("stock resize marker was accepted in prebuilt STORAGE")


def retroarch_progress_default_test() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-retroarch-progress-") as temporary:
        root = Path(temporary)
        rootfs = root / "rootfs"
        config = rootfs / "usr/config/retroarch/retroarch.cfg"
        config.parent.mkdir(parents=True)
        config.write_text(
            'input_audio_mute = "f9"\n'
            'input_volume_down = "subtract"\n'
            'input_volume_up = "add"\n'
            'network_cmd_enable = "true"\n'
            'joypad_autoconfig_dir = "/tmp/joypads"\n'
            'sort_savestates_enable = "true"\n'
            'video_font_enable = "true"\n'
            'video_shader_enable = "false"\n'
        )
        gambatte_override = (
            rootfs / "usr/config/retroarch/config/Gambatte/Gambatte.opt"
        )
        gambatte_override.parent.mkdir(parents=True)
        gambatte_override.write_text(
            'gambatte_gb_colorization = "disabled"\n'
            'gambatte_gb_palette = "GB - DMG"\n'
        )
        profiles = rootfs / "etc/retroarch-joypad-autoconfig"
        profiles.mkdir(parents=True)
        for name in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
            inherited = [
                'input_r2_btn = "7"',
                'input_b_btn = "0"', 'input_a_btn = "1"',
                'input_x_btn = "2"', 'input_y_btn = "3"',
                'input_select_btn = "12"', 'input_start_btn = "13"',
            ]
            for action in BUILDER.RETROARCH_HOTKEY_ACTIONS:
                for suffix in ("", "_axis", "_btn", "_mbtn"):
                    inherited.append(f'input_{action}{suffix} = "2"')
            inherited.append('input_menu_toggle_gamepad_combo = "2"')
            (profiles / name).write_text("\n".join(inherited) + "\n")

        storage = root / "storage"
        BUILDER.copy_defaults(rootfs, storage)
        BUILDER.patch_retroarch(rootfs)
        BUILDER.patch_storage_progress_config(storage)
        deployed_joypads = storage / "joypads"
        deployed_joypads.mkdir()
        for name in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
            deployed = deployed_joypads / name
            shutil.copyfile(profiles / name, deployed)
            for action in BUILDER.RETROARCH_HOTKEY_ACTIONS:
                for suffix in ("", "_axis", "_btn", "_mbtn"):
                    require(
                        BUILDER.retroarch_config_value(
                            deployed, f"input_{action}{suffix}"
                        ) == "nul",
                        f"factory hotkey sanitization missed {action}{suffix}",
                    )
            require(
                BUILDER.retroarch_config_value(
                    deployed, "input_menu_toggle_gamepad_combo"
                ) == "0",
                "factory hotkey sanitization retained a menu combo",
            )
            for key, expected in (
                ("input_b_btn", "0"), ("input_a_btn", "1"),
                ("input_x_btn", "2"), ("input_y_btn", "3"),
                ("input_select_btn", "12"), ("input_start_btn", "13"),
            ):
                require(
                    BUILDER.retroarch_config_value(deployed, key) == expected,
                    f"factory hotkey sanitization changed gameplay mapping {key}",
                )
        copied = storage / ".config/retroarch/retroarch.cfg"
        require(
            BUILDER.retroarch_config_value(copied, "savestate_directory") ==
            BUILDER.GAME_PROGRESS_STATE_DIR,
            "patched savestate directory was not copied into the active STORAGE configuration",
        )
        require(
            BUILDER.retroarch_config_value(copied, "sort_savestates_enable") == "true",
            "factory config patch changed the stock sorting setting",
        )
        require(
            BUILDER.retroarch_config_value(copied, "video_font_enable") == "false" and
            BUILDER.retroarch_config_value(copied, "video_shader_enable") == "true",
            "factory defaults do not suppress RetroArch notifications and enable shaders",
        )
        core_options = storage / ".config/retroarch/retroarch-core-options.cfg"
        require(
            BUILDER.retroarch_config_value(core_options,
                                           "gambatte_gb_colorization") == "GBC",
            "factory defaults do not select Gambatte GBC compatibility colorization",
        )
        gambatte_override = copied.parent / "config/Gambatte/Gambatte.opt"
        require(
            BUILDER.retroarch_config_value(
                gambatte_override, "gambatte_gb_colorization"
            ) == "GBC",
            "factory defaults did not override a stale Gambatte per-core setting",
        )
        require(
            BUILDER.retroarch_config_value(
                gambatte_override, "gambatte_gb_palette"
            ) == "GB - DMG",
            "factory colorization setting changed another Gambatte option",
        )
        profile_root = storage / ".config/kiddos/retroarch"
        profile_root.mkdir(parents=True)
        for name in ("gb.cfg", "gbc.cfg", "handheld-lcd.glslp"):
            shutil.copyfile(ROOT / "device/working-ui/retroarch-profiles" / name,
                            profile_root / name)
        BUILDER.validate_effective_gb_presentation(storage)
        gambatte_override.write_text(
            'gambatte_gb_colorization = "disabled"\n'
        )
        try:
            BUILDER.validate_effective_gb_presentation(storage)
        except ValueError as error:
            require("per-core override" in str(error),
                    "effective-config audit missed Gambatte's per-core override")
        else:
            raise AssertionError("a conflicting Gambatte per-core override was accepted")
        gambatte_override.write_text(
            'gambatte_gb_colorization = "GBC"\n'
            'gambatte_gb_palette = "GB - DMG"\n'
        )
        try:
            BUILDER.set_retroarch_config_value(
                copied, "sort_savestates_enable", "true"
            )
            copied.write_text(
                copied.read_text() + 'savestate_directory = "/duplicate"\n'
            )
            BUILDER.set_retroarch_config_value(
                copied, "savestate_directory", BUILDER.GAME_PROGRESS_STATE_DIR
            )
        except ValueError as error:
            require("duplicate active" in str(error),
                    "duplicate save-state settings did not fail closed")
        else:
            raise AssertionError("duplicate save-state configuration was accepted")


def games_template_test() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-games-template-") as temporary:
        root = Path(temporary)
        games = root / "games"
        for name in ("gb", "gbc", "gba", "arcade", "snes", "genesis",
                     "megadrive", "nes", "ngp", "ngpc", "movies", "music",
                     "tvshows"):
            (games / name).mkdir(parents=True, exist_ok=True)
        BUILDER.verify_empty_entertainment_categories(games)
        (games / "movies/example.mp4").write_bytes(b"must not ship")
        try:
            BUILDER.verify_empty_entertainment_categories(games)
        except ValueError as error:
            require("contains entertainment content" in str(error),
                    "GAMES template content failure was not actionable")
        else:
            raise AssertionError("factory GAMES template accepted entertainment content")

        source = root / "source.exfat"
        payload = bytes(1024 * 1024) + b"filesystem template" + bytes(1024 * 1024)
        source.write_bytes(payload)
        template = root / "GAMES.template.exfat"
        BUILDER.copy_sparse(source, template)
        require(template.stat().st_size == len(payload) and
                BUILDER.sha256(template) == BUILDER.sha256(source),
                "sparse GAMES template copy changed bytes or size")


def boot_config_test() -> None:
    fixture_dir = SCRIPT.parent / "tests/fixtures"
    original = (fixture_dir / "rk3326-rppocket_v6_0-linux.dtb.stock.conf").read_bytes()
    expected = (fixture_dir / "rk3326-rppocket_v6_0-linux.dtb.nosplash.conf").read_bytes()
    changed = BUILDER.with_nosplash(original)
    require(changed.count(b"nosplash") == 1, "boot config lacks the single nosplash argument")
    require(changed == expected, "nosplash changed more than the selected APPEND line")
    try:
        BUILDER.with_nosplash(original.replace(b" quiet", b" nofsck"))
    except ValueError:
        pass
    else:
        raise AssertionError("boot config disabled filesystem integrity checks")


def development_source_snapshot_test() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-source-snapshot-") as temporary:
        root = Path(temporary)
        tree_hash, archive_hash = BUILDER.write_source_snapshot(root)
        snapshot = root / "source-snapshot.tar.gz"
        require(len(tree_hash) == 64 and len(archive_hash) == 64,
                "development source snapshot hashes are malformed")
        require(BUILDER.sha256(snapshot) == archive_hash,
                "development source snapshot archive checksum changed")
        with tarfile.open(snapshot, "r:gz") as archive:
            names = set(archive.getnames())
        require("tools/release-image/system/kiddos-runtime-integrity.py" in names,
                "development source snapshot omitted the persistent integrity verifier")
        require("device/working-ui/assets/branding/kiddos-home-badge.png" in names,
                "development source snapshot omitted the approved Home badge")
        require("device/working-ui/assets/bezels/kiddos-minimal-bezel.png" in names,
                "development source snapshot omitted the original gameplay bezel")
        bezel_manifest = json.loads((ROOT / "design/kiddos-bezels/viewports.json")
                                    .read_text(encoding="utf-8"))
        for entry in bezel_manifest.values():
            require(f"design/kiddos-bezels/{entry['png']}" in names,
                    f"development source snapshot omitted an approved bezel: {entry['png']}")
            for theme_asset in entry.get("theme_assets", {}).values():
                require(f"design/kiddos-bezels/{theme_asset}" in names,
                        f"development source snapshot omitted a themed bezel: {theme_asset}")
        require("device/working-ui/ui/HomeHeaderLayout.hpp" in names,
                "development source snapshot omitted the current Home layout")
        require("device/working-ui/ui/SharedHeader.cpp" in names and
                "device/working-ui/ui/SharedHeader.hpp" in names,
                "development source snapshot omitted the shared header")
        require(not any("Totoro.mp4" in name or "Pokemon" in name
                        for name in names),
                "private test media leaked into the development OS source snapshot")


def mpv_video_overlay_capability_test() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-mpv-capabilities-") as temporary:
        rootfs = Path(temporary)
        player = rootfs / "usr/bin/mpv"
        player.parent.mkdir(parents=True)
        player.write_bytes(
            b"osd-overlay\0overlay-add\0overlay-remove\0"
            b"video-aspect-override\0panscan\0"
        )
        BUILDER.verify_mpv_video_overlay_capabilities(rootfs)
        player.write_bytes(b"osd-overlay\0overlay-add\0")
        try:
            BUILDER.verify_mpv_video_overlay_capabilities(rootfs)
        except ValueError as error:
            require("overlay-remove" in str(error),
                    "MPV capability failure did not identify missing commands")
        else:
            raise AssertionError("MPV binary missing video overlay commands was accepted")


def test() -> None:
    BUILDER.geometry_check()
    require(BUILDER.P1_START == 32768 and BUILDER.P1_SIZE == 4194304,
            "RETROPIXEL geometry changed")
    require(BUILDER.P2_START == 4227072 and BUILDER.P2_SIZE == 1048576 and
            BUILDER.EXPANDED_P2_SIZE == 2064385,
            "compact and expanded STORAGE geometry changed")
    require(BUILDER.P3_START == 6324224 and
            BUILDER.MIN_CARD_BYTES ==
            (BUILDER.P3_START + BUILDER.MIN_GAMES_SECTORS) * BUILDER.SECTOR,
            "capacity-based GAMES start or minimum card capacity changed")
    require(BUILDER.GAMES_TEMPLATE_BYTES == 128 * 1024 * 1024,
            "standalone content-free GAMES validation template changed")
    require(BUILDER.GAMES_GUID == "2d5d765b-f0b0-4b5d-8e49-2dd77c6d5e5f",
            "GAMES exFAT volume GUID changed")
    require(BUILDER.EXPECTED["kernel"] ==
            "3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be",
            "byte-for-byte stock KERNEL pin changed")
    require("orphan_file" not in BUILDER.STORAGE_EXT4_FEATURES and
            "64bit" not in BUILDER.STORAGE_EXT4_FEATURES and
            "metadata_csum_seed" not in BUILDER.STORAGE_EXT4_FEATURES,
            "STORAGE enables a feature absent from the retained stock-checker baseline")
    storage_default_test()
    retroarch_progress_default_test()
    games_template_test()
    boot_config_test()
    development_source_snapshot_test()
    mpv_video_overlay_capability_test()

    source = SCRIPT.read_text(encoding="utf-8")
    require("patch_initramfs" not in source and "INITRAMFS_OFFSET" not in source,
            "active factory builder still repacks the stock initramfs")
    require('"-O", "^orphan_file,^64bit,^metadata_csum_seed"' in source,
            "ext4 formatter does not disable checker-incompatible features")
    for unit in ("fs-resize.service", "fs-resize.target", "userconfig.service",
                 "usercache.service", "amberelec.target", "amberelec-autostart.service",
                 "emustation.service", "webui.service"):
        require(unit in source, f"generated SYSTEM removal/mask inventory omitted {unit}")
    require("default.target\").symlink_to(\"kiddos.target\"" in source,
            "generated SYSTEM does not select KiddOS as default target")
    require("kiddos-storage-seed.service" not in source,
            "stock-dependent storage installer remains in the active builder")
    require("STOCK_SYSTEM_PLACEHOLDER" not in source,
            "factory image builder is incomplete")
    require("--development-intermediate" in source and
            "source-snapshot.tar.gz" in source,
            "explicit development-image mode does not preserve its source inputs")
    require('rootfs / "usr/cache/shadow"' in source,
            "obsolete stock user-cache source remains in the final SYSTEM")

    system = ROOT / "tools/release-image/system"
    target = (system / "kiddos.target").read_text()
    home = (system / "kiddos-home.service").read_text()
    hardware = (system / "kiddos-hardware.service").read_text()
    runtime = (system / "kiddos-runtime-integrity.service").read_text()
    identity = (system / "kiddos-identity.service").read_text()
    require("Requires=multi-user.target" in target, "KiddOS target skips normal Linux initialization")
    require("ExecStart=/storage/roms/.kiddos/kiddos-ui" in home,
            "KiddOS Home is not launched directly by systemd")
    require("Requires=kiddos-runtime-integrity.service kiddos-hardware.service" in home,
            "KiddOS Home can race required runtime/hardware readiness")
    require("ExecStart=/storage/roms/.kiddos/retropixel-server --apply" in hardware,
            "accepted hardware service is not launched directly")
    require("RequiresMountsFor=/storage/roms" in runtime,
            "runtime recovery is not ordered after the prebuilt GAMES mount")
    resize = (system / "kiddos-firstboot-resize.service").read_text()
    games_mount = (system / "storage-roms.mount").read_text()
    require("ConditionPathExists=/storage/.please_resize_me" in resize and
            "After=local-fs.target storage.mount systemd-udevd.service" in resize and
            "Before=storage-roms.mount kiddos.target" in resize,
            "first-boot capacity expansion is not ordered before KiddOS startup")
    require("After=local-fs.target storage.mount kiddos-firstboot-resize.service" in games_mount and
            "What=/dev/disk/by-label/GAMES" in games_mount,
            "GAMES mount does not follow expansion or preserve its label contract")
    require("After=machine-id.service" in identity,
            "unique hostname generation is not ordered after machine identity")
    storage_default_test()
    print("PASS: compact expandable geometry, offline factory defaults and KiddOS startup contract")


if __name__ == "__main__":
    test()
