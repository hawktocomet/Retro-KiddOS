#!/usr/bin/env python3
"""Build a compact, expandable KiddOS development or release image offline."""

from __future__ import annotations

import argparse
import fcntl
import gzip
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
import uuid

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))


ROOT = Path(__file__).resolve().parents[2]
SCRIPT_DIR = Path(__file__).resolve().parent
STOCK = Path(os.environ.get(
    "KIDDOS_STOCK_IMAGE",
    str(Path.home() / "Projects/Retro-Pixel-Pocket/Archives/RETRO-PIXEL-POCKET-V1.1.3.img"),
))
INPUTS = Path(os.environ.get("KIDDOS_FACTORY_INPUTS", str(Path.home() / "kiddos-factory-inputs")))
AIRCRACK = Path(os.environ.get("KIDDOS_AIRCRACK_MODULE", str(INPUTS / "8188eu.ko")))
DTB = Path(os.environ.get(
    "KIDDOS_ACCEPTED_LINUX_DTB",
    str(INPUTS / "candidate-pwm-owned-backlight-linux.dtb"),
))
UI = Path(os.environ.get(
    "KIDDOS_ACCEPTED_UI",
    str(INPUTS / "kiddos-ui-stabilization-2026-12-09"),
))
HARDWARE = Path(os.environ.get("KIDDOS_ACCEPTED_HARDWARE", str(INPUTS / "retropixel-server")))
WORKSPACE = Path(os.environ.get(
    "KIDDOS_BUILD_WORKSPACE", str(ROOT.parent / "Build-Workspace")
))
GAME_OVERLAY = Path(os.environ.get(
    "KIDDOS_ACCEPTED_GAME_OVERLAY",
    str(WORKSPACE / "build/arm64/libkiddos-system-overlay.so"),
))
SCRATCH_ROOT = Path(os.environ.get(
    "KIDDOS_IMAGE_SCRATCH_ROOT", str(WORKSPACE / ".kiddos-image-scratch")
))
SOURCE_DATE_EPOCH = 1796601600
SECTOR = 512
P1_START = 32768
P1_SIZE = 4194304
P2_START = 4227072
P2_SIZE = 2_064_385
P3_START = 6_324_224
P3_SIZE = 9_199_616
CARD_BYTES = 7_948_206_080
EXPANDED_P2_SIZE = 2_064_385
GAMES_TEMPLATE_BYTES = P3_SIZE * SECTOR
MIN_GAMES_SECTORS = 2097152
MIN_CARD_BYTES = (P3_START + MIN_GAMES_SECTORS) * SECTOR
SYSTEM_OFFSET = 16777216
STORAGE_UUID = "66a1cba6-bd6c-4d85-8545-c508246ae2ee"
STORAGE_LABEL = "STORAGE"
BOOT_UUID = "1212-3801"
BOOT_LABEL = "RETROPIXEL"
GAMES_LABEL = "GAMES"
GAMES_GUID = "2d5d765b-f0b0-4b5d-8e49-2dd77c6d5e5f"
GAME_PROGRESS_STATE_DIR = "/storage/.config/kiddos/game-progress/states"
LEGACY_RESIZE_GATED_UNITS = (
    "kiddos-identity.service", "kiddos-runtime-integrity.service",
    "kiddos-hardware.service", "kiddos-home.service",
    "kiddos-wifi-policy.service", "kiddos-offline-network-recovery.service",
    "kiddos-storage-sync.service", "kiddos-journal-storage.service",
    "kiddos-boot-diagnostics.service", "kiddos-boot-diagnostics-snapshot.service",
    "kiddos-boot-diagnostics.timer", "rpp-wireless-select.service",
    "rpp-wireless-consume.service", "rpp-wireless-health.service",
    "rpp-wireless-health.timer", "rpp-wireless-clean-shutdown.service",
    "tmp-assets.mount", "tmp-cores.mount", "tmp-database.mount",
    "tmp-joypads.mount", "tmp-overlays.mount", "tmp-shaders.mount",
    "swap.service",
)
RETROARCH_HOTKEY_ACTIONS = (
    "ai_service", "audio_mute", "cheat_index_minus", "cheat_index_plus",
    "cheat_toggle", "close_content", "desktop_menu_toggle",
    "disk_eject_toggle", "disk_next", "disk_prev", "enable_hotkey",
    "exit_emulator", "fps_toggle", "frame_advance", "game_focus_toggle",
    "grab_mouse_toggle", "hold_fast_forward", "hold_slowmotion",
    "load_state", "menu_toggle", "movie_record_toggle",
    "netplay_game_watch", "netplay_host_toggle", "osk_toggle",
    "pause_toggle", "recording_toggle", "reset", "rewind", "save_state",
    "screenshot", "send_debug_info", "shader_next", "shader_prev",
    "state_slot_decrease", "state_slot_increase", "streaming_toggle",
    "toggle_fast_forward", "toggle_fullscreen", "toggle_slowmotion",
    "volume_down", "volume_up",
)
INTERMEDIATE_DEVELOPMENT_IMAGE_NAME = "kiddos-os.img"
CHRISTMAS_RELEASE_IMAGE_NAME = "kiddos-compact-expandable-release.img"
DISK_ID = 0xC2D0771B

EXPECTED = {
    "stock": "5239be9be3de5fe0cb41451de4ae478acb574f2e9e96420b3e956127e5504acd",
    "kernel": "3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be",
    "aircrack": os.environ.get("KIDDOS_EXPECTED_AIRCRACK_SHA256", "2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf"),
    "dtb": os.environ.get("KIDDOS_EXPECTED_DTB_SHA256", "5f4036f72c614ecd93fe2b580c4a4143e244be9c3999b814d1f350878cd8d34c"),
    "ui": os.environ.get("KIDDOS_EXPECTED_UI_SHA256", "6ad86f3cc308569f6447a3f255d7a9bbe2ce03393617d689753aa29d76e5fcf0"),
    "hardware": os.environ.get("KIDDOS_EXPECTED_HARDWARE_SHA256", "16b2024033fd49fc8732922b5762914b8d43fcde914f563eb397b8431fd01587"),
    "game_overlay": os.environ.get(
        "KIDDOS_EXPECTED_GAME_OVERLAY_SHA256",
        "22f9c9b18ccb91876e1d0148f1babf0be008766d4cdbdcdc09ed61473fedac4f",
    ),
}
EXPECTED_DEVICE_TREE = "0efe60aa0d500f83d054e6b7b8ed9f6c67bc9b42"
DEVELOPMENT_BASE_COMMIT = "cf37f1fe677f29fc2059c71fa86f5de0d56b2088"
AIRCRACK_VERSION = os.environ.get("KIDDOS_EXPECTED_AIRCRACK_VERSION", "v5.3.9_28540.20180627")
AIRCRACK_SRCVERSION = os.environ.get("KIDDOS_EXPECTED_AIRCRACK_SRCVERSION", "533BB7E5866E52F63B9ACCB")
KERNEL_RELEASE = "4.4.189"
DTB_NAME = "rk3326-rppocket_v6_0-linux.dtb"
LOGO_PROFILES = {
    "both": {"uboot": True, "kernel": True, "initramfs": True},
    "bootloader-only": {"uboot": True, "kernel": False, "initramfs": False},
    "kernel-only": {"uboot": False, "kernel": True, "initramfs": False},
    "initramfs-only": {"uboot": False, "kernel": False, "initramfs": True},
    "kernel-initramfs-only": {"uboot": False, "kernel": True, "initramfs": True},
    "none": {"uboot": False, "kernel": False, "initramfs": False},
}
STORAGE_EXT4_FEATURES = frozenset({
    "has_journal", "ext_attr", "resize_inode", "dir_index", "filetype",
    "extent", "flex_bg", "sparse_super", "large_file", "huge_file",
    "dir_nlink", "extra_isize", "metadata_csum",
})


def run(args: list[str], *, env: dict[str, str] | None = None,
        capture: bool = False) -> str:
    print("+ " + " ".join(str(arg) for arg in args))
    result = subprocess.run(
        [str(arg) for arg in args],
        check=True,
        text=True,
        stdout=subprocess.PIPE if capture else None,
        stderr=subprocess.STDOUT if capture else None,
        env=env,
    )
    return result.stdout or "" if capture else ""


def mtools_run(args: list[str], config_path: Path,
               drives: dict[str, tuple[Path, int]], *, capture: bool = False) -> str:
    """Run mtools against explicit image files and offsets.

    The vendor FAT BPB uses CHS geometry that mtools rejects as invalid even
    though fsck.vfat and the handheld accept it.  mtools_skip_check is scoped
    to this generated config and never changes filesystem contents.
    """
    lines = ["mtools_skip_check=1"]
    for letter, (image, offset) in drives.items():
        escaped = str(image.resolve()).replace('"', '\\"')
        lines.append(f'drive {letter}: file="{escaped}" offset={offset}')
    config_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    env = os.environ.copy()
    env["MTOOLSRC"] = str(config_path)
    return run(args, env=env, capture=capture)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def copy_sparse(source: Path, destination: Path) -> None:
    size = source.stat().st_size
    with source.open("rb") as input_stream, destination.open("xb") as output_stream:
        output_stream.truncate(size)
        offset = 0
        while block := input_stream.read(1024 * 1024):
            if block.strip(b"\0"):
                output_stream.seek(offset)
                output_stream.write(block)
            offset += len(block)
        output_stream.flush()
        os.fsync(output_stream.fileno())
    if destination.stat().st_size != size:
        raise ValueError("sparse GAMES template copy has the wrong logical size")


def require_hash(path: Path, key: str) -> None:
    if not path.is_file():
        raise ValueError(f"required source artifact is missing: {path}")
    actual = sha256(path)
    if actual != EXPECTED[key]:
        raise ValueError(f"{key} checksum mismatch: {actual}")


def require_tools() -> None:
    tools = (
        "sha256sum", "sfdisk", "blkid", "mcopy", "mdir", "mtype", "mdel",
        "mlabel", "unsquashfs", "mksquashfs", "mkfs.ext4", "mkfs.exfat",
        "e2fsck", "fsck.vfat", "fsck.exfat", "dump.exfat", "debugfs",
        "fakeroot", "modinfo", "readelf", "rsync", "systemd-analyze",
        "normalize-fat-timestamps.py", "magick", "file", "gzip", "dd",
        "udisksctl", "losetup", "findmnt", "exfatlabel",
    )
    for tool in tools:
        if tool == "normalize-fat-timestamps.py":
            if not (SCRIPT_DIR / tool).is_file():
                raise ValueError(f"missing build helper: {SCRIPT_DIR / tool}")
        elif shutil.which(tool) is None:
            raise ValueError(f"missing required tool: {tool}")
    if not Path("/usr/bin/time").is_file():
        raise ValueError("missing required tool: /usr/bin/time")
    for tool in ("mksquashfs", "unsquashfs"):
        version = subprocess.run(
            [tool, "-version"], check=False, text=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if "4.7.5" not in version.stdout:
            raise ValueError(f"{tool} 4.7.5 is required")


def validate_inputs(*, development_intermediate: bool = False) -> None:
    require_hash(STOCK, "stock")
    require_hash(AIRCRACK, "aircrack")
    require_hash(DTB, "dtb")
    if development_intermediate:
        if UI.is_symlink() or not UI.is_file() or not UI.stat().st_mode & stat.S_IXUSR:
            raise ValueError(f"intermediate-development UI must be an executable file: {UI}")
        require_hash(UI, "ui")
    else:
        require_hash(UI, "ui")
    require_hash(HARDWARE, "hardware")
    require_hash(GAME_OVERLAY, "game_overlay")
    overlay_header = run(["readelf", "-h", GAME_OVERLAY], capture=True)
    if "AArch64" not in overlay_header or "DYN" not in overlay_header:
        raise ValueError("game-control overlay must be an ARM64 shared object")
    device_tree = run(
        ["git", "-C", ROOT, "rev-parse", "HEAD:device"], capture=True
    ).strip()
    if not development_intermediate and device_tree != EXPECTED_DEVICE_TREE:
        raise ValueError("release application source tree differs from its pinned baseline")
    if not development_intermediate:
        result = subprocess.run(
            ["git", "-C", str(ROOT), "diff", "--quiet", "HEAD", "--", "device"],
            check=False,
        )
        if result.returncode != 0:
            raise ValueError("handheld application has uncommitted source changes")
    if run(["modinfo", "-F", "vermagic", AIRCRACK], capture=True).strip() != \
            f"{KERNEL_RELEASE} SMP mod_unload aarch64":
        raise ValueError("Aircrack module vermagic is incompatible with the stock kernel")
    if run(["modinfo", "-F", "version", AIRCRACK], capture=True).strip() != AIRCRACK_VERSION:
        raise ValueError("Aircrack module version differs from the accepted build")
    if run(["modinfo", "-F", "srcversion", AIRCRACK], capture=True).strip() != AIRCRACK_SRCVERSION:
        raise ValueError("Aircrack module srcversion differs from the accepted build")
    for path in (UI, HARDWARE):
        header = run(["readelf", "-h", path], capture=True)
        if "AArch64" not in header:
            raise ValueError(f"accepted runtime binary is not AArch64: {path}")


def install(source: Path, target: Path, mode: int | None = None) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)
    if mode is None:
        mode = stat.S_IMODE(source.stat().st_mode)
    target.chmod(mode)


def replace_once(path: Path, old: str, new: str) -> None:
    data = path.read_text(encoding="utf-8")
    count = data.count(old)
    if count != 1:
        raise ValueError(f"{path}: expected one {old.strip()!r}, found {count}")
    path.write_text(data.replace(old, new), encoding="utf-8")


def set_retroarch_config_value(path: Path, wanted: str, value: str) -> None:
    lines = path.read_text(encoding="utf-8").splitlines(keepends=True)
    matches = []
    for index, line in enumerate(lines):
        stripped = line.lstrip()
        if stripped.startswith(("#", ";")):
            continue
        key, separator, _ = line.partition("=")
        if separator and key.strip() == wanted:
            matches.append(index)
    if len(matches) > 1:
        raise ValueError(f"{path}: duplicate active RetroArch setting {wanted}")
    replacement = f'{wanted} = "{value}"\n'
    if matches:
        lines[matches[0]] = replacement
    else:
        if lines and not lines[-1].endswith(("\n", "\r")):
            lines[-1] += "\n"
        lines.append(replacement)
    path.write_text("".join(lines), encoding="utf-8")


def retroarch_config_value_text(text: str, wanted: str,
                                source: str = "RetroArch configuration") -> str | None:
    found: list[str] = []
    for line in text.splitlines():
        stripped = line.lstrip()
        if not stripped or stripped.startswith(("#", ";")):
            continue
        key, separator, raw = line.partition("=")
        if not separator or key.strip() != wanted:
            continue
        raw = raw.strip()
        if raw.startswith('"'):
            closing = raw.find('"', 1)
            if closing < 0 or raw[closing + 1:].strip():
                raise ValueError(f"{source}: malformed quoted RetroArch setting {wanted}")
            found.append(raw[1:closing])
        else:
            found.append(raw.split("#", 1)[0].split(";", 1)[0].strip())
    if len(found) > 1:
        raise ValueError(f"{source}: duplicate active RetroArch setting {wanted}")
    return found[0] if found else None


def retroarch_config_value(path: Path, wanted: str) -> str | None:
    return retroarch_config_value_text(
        path.read_text(encoding="utf-8"), wanted, str(path)
    )


def disable_retroarch_native_hotkeys(path: Path) -> None:
    for action in RETROARCH_HOTKEY_ACTIONS:
        for suffix in ("", "_axis", "_btn", "_mbtn"):
            set_retroarch_config_value(path, f"input_{action}{suffix}", "nul")
    set_retroarch_config_value(path, "input_menu_toggle_gamepad_combo", "0")


def patch_retroarch(rootfs: Path) -> None:
    config = rootfs / "usr/config/retroarch/retroarch.cfg"
    for old, new in (
        ('input_audio_mute = "f9"\n', 'input_audio_mute = "nul"\n'),
        ('input_volume_down = "subtract"\n', 'input_volume_down = "nul"\n'),
        ('input_volume_up = "add"\n', 'input_volume_up = "nul"\n'),
        ('network_cmd_enable = "true"\n', 'network_cmd_enable = "false"\n'),
        ('joypad_autoconfig_dir = "/tmp/joypads"\n',
         'joypad_autoconfig_dir = "/storage/joypads"\n'),
    ):
        replace_once(config, old, new)
    set_retroarch_config_value(
        config, "savestate_directory", GAME_PROGRESS_STATE_DIR
    )
    set_retroarch_config_value(config, "video_font_enable", "false")
    set_retroarch_config_value(config, "video_shader_enable", "true")
    for name in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
        profile = rootfs / "etc/retroarch-joypad-autoconfig" / name
        disable_retroarch_native_hotkeys(profile)
        replace_once(profile, 'input_r2_btn = "7"\n', 'input_r2_btn = "nul"\n')


def copy_defaults(rootfs: Path, storage: Path) -> None:
    config = storage / ".config"
    config.mkdir(parents=True, exist_ok=True)
    source = rootfs / "usr/config"
    original_modes: list[tuple[Path, int]] = []
    pending = [source]
    while pending:
        current = pending.pop()
        info = current.lstat()
        if stat.S_ISLNK(info.st_mode):
            continue
        mode = stat.S_IMODE(info.st_mode)
        original_modes.append((current, mode))
        if stat.S_ISDIR(info.st_mode):
            current.chmod(mode | 0o500)
            pending.extend(current.iterdir())
        else:
            current.chmod(mode | 0o400)
    try:
        run([
            "rsync", "-a", "--ignore-existing",
            "--exclude=es-theme-art-book-next", "--exclude=es_systems.cfg",
            str(source) + "/", str(config) + "/",
        ])
    finally:
        for path, mode in reversed(original_modes):
            path.chmod(mode)


def patch_storage_progress_config(storage: Path) -> None:
    # GameLauncher passes the writable STORAGE config to RetroArch. Keep the
    # effective launch configuration in step with the read-only system default.
    config = storage / ".config/retroarch/retroarch.cfg"
    if not config.is_file():
        raise ValueError("STORAGE RetroArch configuration is missing")
    set_retroarch_config_value(
        config, "savestate_directory", GAME_PROGRESS_STATE_DIR
    )
    set_retroarch_config_value(config, "video_font_enable", "false")
    set_retroarch_config_value(config, "video_shader_enable", "true")

    core_options = storage / ".config/retroarch/retroarch-core-options.cfg"
    core_options.parent.mkdir(parents=True, exist_ok=True)
    if not core_options.exists():
        core_options.write_text("", encoding="utf-8")
    set_retroarch_config_value(
        core_options, "gambatte_gb_colorization", "GBC"
    )

    # Stock defaults and upgraded STORAGE volumes can retain a more-specific
    # core override. Set the exact file RetroArch reads for Gambatte too.
    gambatte_override = (
        storage / ".config/retroarch/config/Gambatte/Gambatte.opt"
    )
    gambatte_override.parent.mkdir(parents=True, exist_ok=True)
    if not gambatte_override.exists():
        gambatte_override.write_text("", encoding="utf-8")
    set_retroarch_config_value(
        gambatte_override, "gambatte_gb_colorization", "GBC"
    )


def validate_effective_gb_presentation(storage: Path) -> None:
    """Audit the writable RetroArch config and all GB/GBC launch layers."""
    active = storage / ".config/retroarch/retroarch.cfg"
    expected = {
        "video_font_enable": "false",
        "video_shader_enable": "true",
        "savestate_directory": GAME_PROGRESS_STATE_DIR,
    }
    for name, value in expected.items():
        if retroarch_config_value(active, name) != value:
            raise ValueError(
                f"effective RetroArch configuration has the wrong {name}"
            )

    for name in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
        joypad = storage / "joypads" / name
        if not joypad.is_file():
            raise ValueError(f"RetroArch joypad autoconfiguration is missing: {name}")
        for action in RETROARCH_HOTKEY_ACTIONS:
            for suffix in ("", "_axis", "_btn", "_mbtn"):
                key = f"input_{action}{suffix}"
                if retroarch_config_value(joypad, key) != "nul":
                    raise ValueError(
                        f"RetroArch gameplay shortcut remains in {name}: {key}"
                    )
        if retroarch_config_value(
                joypad, "input_menu_toggle_gamepad_combo") != "0":
            raise ValueError(f"RetroArch menu combo remains active in {name}")
        for key, value in (
            ("input_b_btn", "0"), ("input_a_btn", "1"),
            ("input_x_btn", "2"), ("input_y_btn", "3"),
            ("input_select_btn", "12"), ("input_start_btn", "13"),
        ):
            if retroarch_config_value(joypad, key) != value:
                raise ValueError(
                    f"RetroArch normal gameplay mapping changed in {name}: {key}"
                )

    options = storage / ".config/retroarch/retroarch-core-options.cfg"
    if retroarch_config_value(options, "gambatte_gb_colorization") != "GBC":
        raise ValueError("effective Gambatte colorization is not GBC compatibility mode")
    gambatte_override = (
        storage / ".config/retroarch/config/Gambatte/Gambatte.opt"
    )
    if retroarch_config_value(
            gambatte_override, "gambatte_gb_colorization") != "GBC":
        raise ValueError("Gambatte per-core override is not GBC compatibility mode")

    profile_root = storage / ".config/kiddos/retroarch"
    for profile in (profile_root / "gb.cfg", profile_root / "gbc.cfg"):
        if not profile.is_file():
            raise ValueError(f"GB/GBC RetroArch profile is missing: {profile.name}")
        for action in RETROARCH_HOTKEY_ACTIONS:
            for suffix in ("", "_axis", "_btn", "_mbtn"):
                key = f"input_{action}{suffix}"
                if retroarch_config_value(profile, key) != "nul":
                    raise ValueError(
                        f"native RetroArch shortcut remains in {profile.name}: {key}"
                    )
        if retroarch_config_value(
                profile, "input_menu_toggle_gamepad_combo") != "0":
            raise ValueError(
                f"native RetroArch menu combo remains in {profile.name}"
            )
        for key in ("video_font_enable", "video_shader_enable"):
            if retroarch_config_value(profile, key) is not None:
                raise ValueError(
                    f"{profile.name} overrides effective Kid Mode setting {key}"
                )

    preset = profile_root / "handheld-lcd.glslp"
    preset_text = preset.read_text(encoding="utf-8")
    if ('shader0 = "/usr/share/common-shaders/handheld/shaders/lcd1x.glsl"'
            not in preset_text or 'filter_linear0 = "false"' not in preset_text):
        raise ValueError("GB/GBC LCD preset no longer selects nearest-filtered lcd1x")

    launcher = (ROOT / "device/working-ui/services/GameLauncher.cpp").read_text(
        encoding="utf-8"
    )
    launch_arguments = (
        ROOT / "device/working-ui/services/RetroArchLaunchArguments.hpp"
    ).read_text(encoding="utf-8")
    launch_test = (
        ROOT / "device/working-ui/tests/game_launch_profile_test.cpp"
    ).read_text(encoding="utf-8")
    if ("execv(RETROARCH, launchArgv.data())" not in launcher or
            'GameDisplayProfileStore::shaderPath(display.effect)' not in launcher or
            '"--config", configPath' not in launch_arguments or
            '"--appendconfig", runtimeProfilePath' not in launch_arguments or
            "if (!shaderPath.empty())" not in launch_arguments or
            'arguments.emplace_back("--set-shader")' not in launch_arguments or
            "expectedCleanArguments" not in launch_test or
            "expectedShaderArguments" not in launch_test):
        raise ValueError("game launch no longer applies its effective config and selected shader preset")


def create_games_tree(rootfs: Path, storage: Path, games: Path,
                      branding: Path) -> None:
    roms = games
    runtime = roms / ".kiddos"
    for name in (
        "gb", "gbc", "gba", "arcade", "snes", "genesis", "megadrive",
        "nes", "ngp", "ngpc", "movies", "music", "tvshows",
    ):
        (roms / name).mkdir(parents=True, exist_ok=True)
    (roms / "gamedata/retroarch").mkdir(parents=True, exist_ok=True)
    (storage / ".config/kiddos/game-progress/states").mkdir(
        parents=True, exist_ok=True
    )
    (storage / "roms").mkdir(parents=True, exist_ok=True)
    runtime.mkdir(parents=True, exist_ok=True)  # Legacy card marker; no runtime payloads.
    install(UI, rootfs / "usr/bin/kiddos-ui", 0o755)
    install(HARDWARE, rootfs / "usr/libexec/kiddos/retropixel-server", 0o755)
    install(ROOT / "device/working-ui/wifi_helper.py",
            rootfs / "usr/libexec/kiddos/wifi-helper", 0o755)
    install(GAME_OVERLAY,
            rootfs / "usr/lib/kiddos/libkiddos-system-overlay.so", 0o755)
    asset_root = ROOT / "device/working-ui/assets"
    asset_files = (
        asset_root / "cc0-icons/games.png",
        asset_root / "cc0-icons/movies.png",
        asset_root / "cc0-icons/music.png",
        asset_root / "cc0-icons/tv-shows.png",
        asset_root / "branding/retro-kiddos-emblem.png",
        asset_root / "branding/kiddos-home-badge.png",
        asset_root / "platform-icons/platform-icons.png",
        asset_root / "tabler-icons/settings.png",
        asset_root / "tabler-icons/lock.png",
        asset_root / "tabler-icons/arrows-move.png",
        asset_root / "tabler-icons/circle-letter-a.png",
        asset_root / "tabler-icons/LICENSE",
        asset_root / "lucide-icons/LICENSE",
    )
    system_assets = rootfs / "usr/share/kiddos/ui-assets"
    for source in asset_files:
        name = source.name
        if source.parent.name == "lucide-icons":
            name = "lucide-icons-LICENSE.txt"
        install(source, system_assets / name, 0o644)
    install(branding / "kiddos-boot-logo-720.png",
            rootfs / "usr/share/kiddos-release/branding/kiddos-boot-logo-720.png", 0o644)
    install(branding / "kiddos-boot-logo-640x480.png",
            rootfs / "usr/config/splash/splash-640.png", 0o644)

    profiles = ROOT / "device/working-ui/retroarch-profiles"
    for name in (
        "gb.cfg", "gbc.cfg", "handheld-lcd.glslp", "Gambatte.rmp",
        "GO-Super Gamepad.cfg",
    ):
        if name == "GO-Super Gamepad.cfg":
            source = profiles / name
            target = storage / "joypads" / name
        elif name == "Gambatte.rmp":
            source = profiles / name
            target = storage / ".config/kiddos/retroarch/remaps/Gambatte" / name
        elif name in {"gb.cfg", "gbc.cfg", "handheld-lcd.glslp"}:
            source = profiles / name
            target = storage / ".config/kiddos/retroarch" / name
        else:
            continue
        install(source, target, 0o644)
    for name in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
        install(
            rootfs / "etc/retroarch-joypad-autoconfig" / name,
            storage / "joypads" / name,
            0o644,
        )

    font = rootfs / "usr/config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf"
    if not font.is_file() or font.stat().st_size != 240312:
        raise ValueError("stock Cabin-Bold.ttf is missing or has an unexpected size")
    install(font, storage / ".config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf", 0o644)

    config = storage / ".config/kiddos"
    config.mkdir(parents=True, exist_ok=True)
    for name, source in (
        ("mpv-input.conf", ROOT / "device/working-ui/mpv-input.conf"),
        ("alsa-output.conf", ROOT / "device/working-ui/alsa-output.conf"),
    ):
        install(source, config / name, 0o644)
    install(ROOT / "device/working-ui/defaults/home-timezone.conf",
            config / "home-timezone.conf", 0o600)
    (config / "wifi-enabled.conf").write_text("wifi-enabled=0\n", encoding="ascii")
    (config / "slots.conf").write_text(
        "KIDDOS_SLOTS_V1\n" + '""\n' * 16, encoding="utf-8"
    )
    (config / "experience.conf").write_text(
        "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n", encoding="utf-8"
    )
    (config / "audio.conf").write_text(
        "version=1\nvolume=25\nmaximum=40\nmuted=false\n", encoding="ascii"
    )
    (config / "brightness-limit.conf").write_text(
        "version=1\nmaximum=100\n", encoding="ascii"
    )
    for name in ("wifi-enabled.conf", "slots.conf", "experience.conf", "audio.conf",
                 "brightness-limit.conf", "home-timezone.conf"):
        (config / name).chmod(0o600)
    config.chmod(0o700)

    (storage / ".cache/ssh").mkdir(parents=True, exist_ok=True)
    (storage / ".cache/kernel-overlays").mkdir(parents=True, exist_ok=True)
    (storage / ".kiddos-diagnostics").mkdir(mode=0o700, parents=True, exist_ok=True)
    (storage / ".tmp").mkdir(parents=True, exist_ok=True)
    (storage / "cores").mkdir(parents=True, exist_ok=True)
    for name in ("joypads", "assets", "overlays", "shaders", "database"):
        (storage / name).mkdir(parents=True, exist_ok=True)
    for name in ("cores", "joypads", "assets", "overlays", "shaders", "database"):
        (storage / ".tmp" / f"{name}-workdir").mkdir(parents=True, exist_ok=True)

    cache_shadow = storage / ".cache/shadow"
    shadow_source = rootfs / "usr/cache/shadow"
    if not shadow_source.is_file():
        raise ValueError("stock protected shadow default is missing")
    shadow_mode = stat.S_IMODE(shadow_source.stat().st_mode)
    try:
        shadow_source.chmod(shadow_mode | 0o400)
        install(shadow_source, cache_shadow, 0o000)
    finally:
        shadow_source.chmod(shadow_mode)
    (storage / ".cache/ssh").chmod(0o700)
    (storage / ".cache").chmod(0o700)
    (storage / ".cache/kernel-overlays").chmod(0o700)
    (storage / ".kiddos-diagnostics").chmod(0o700)


def create_wireless_state(storage: Path, module: Path) -> None:
    state = storage / ".config/rpp-wireless-persist"
    relative = Path(
        "overlays/aircrack/lib/modules/4.4.189/kernel/drivers/net/"
        "wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
    )
    install(module, state / relative, 0o644)
    (state / "logs").mkdir(parents=True, exist_ok=True)
    (state / "consumed").mkdir(parents=True, exist_ok=True)
    (state / "aircrack.sha256").write_text(EXPECTED["aircrack"] + "\n", encoding="ascii")
    (state / "desired").write_text("aircrack\n", encoding="ascii")
    (state / "aircrack.sha256").chmod(0o600)
    (state / "desired").chmod(0o600)
    (state / "PROVENANCE.txt").write_text(
        "driver=Aircrack-ng 5.3.9\n"
        f"module_version={AIRCRACK_VERSION}\n"
        f"kernel_release={KERNEL_RELEASE}\n"
        f"vermagic={KERNEL_RELEASE} SMP mod_unload aarch64\n"
        f"srcversion={AIRCRACK_SRCVERSION}\n"
        f"sha256={EXPECTED['aircrack']}\n"
        "license=GPL\n"
        "source_report=RetroPixel-Kernel-Investigation-final-report\n",
        encoding="utf-8",
    )
    (state / "PROVENANCE.txt").chmod(0o644)
    state.chmod(0o700)


def runtime_manifest(rootfs: Path) -> dict:
    """Describe the single authoritative runtime copy installed in SYSTEM."""
    specs = [
        (".kiddos/kiddos-ui", "usr/bin/kiddos-ui"),
        (".kiddos/kiddos-ui-launch", "usr/libexec/kiddos-ui-launch"),
        (".kiddos/retropixel-server", "usr/libexec/kiddos/retropixel-server"),
        (".kiddos/wifi_helper.py", "usr/libexec/kiddos/wifi-helper"),
        (".kiddos/libkiddos-system-overlay.so",
         "usr/lib/kiddos/libkiddos-system-overlay.so"),
        (".kiddos/cores/gambatte_libretro.so",
         "usr/lib/libretro/gambatte_libretro.so"),
    ]
    for name in (
        "LICENSE", "arrows-move.png", "circle-letter-a.png", "games.png",
        "kiddos-home-badge.png", "lock.png", "lucide-icons-LICENSE.txt",
        "movies.png", "music.png", "platform-icons.png",
        "retro-kiddos-emblem.png", "settings.png", "tv-shows.png",
    ):
        specs.append((f".kiddos-ui-assets/{name}", f"usr/share/kiddos/ui-assets/{name}"))

    entries = []
    for logical_path, system_path in specs:
        source = rootfs / system_path
        if source.is_symlink() or not source.is_file():
            raise ValueError(f"mandatory SYSTEM runtime file is missing or unsafe: {system_path}")
        entries.append({
            "path": logical_path,
            "system_path": system_path,
            "sha256": sha256(source),
            "size": source.stat().st_size,
            "mode": stat.S_IMODE(source.stat().st_mode),
        })
    entries.sort(key=lambda entry: entry["path"])
    if sha256(rootfs / "usr/bin/kiddos-ui") != EXPECTED["ui"]:
        raise ValueError("SYSTEM UI differs from the sole accepted compiled UI")
    if sha256(rootfs / "usr/libexec/kiddos/retropixel-server") != EXPECTED["hardware"]:
        raise ValueError("SYSTEM hardware service differs from the accepted binary")
    if sha256(rootfs / "usr/lib/kiddos/libkiddos-system-overlay.so") != EXPECTED["game_overlay"]:
        raise ValueError("SYSTEM game-control overlay differs from the accepted source build")
    return {"version": 2, "files": entries}


def unit_link(rootfs: Path, directory: str, unit: str) -> None:
    target_dir = rootfs / "usr/lib/systemd/system" / directory
    target_dir.mkdir(parents=True, exist_ok=True)
    link = target_dir / unit
    if link.is_symlink() or link.exists():
        link.unlink()
    link.symlink_to(f"../{unit}")


def remove_legacy_resize(rootfs: Path) -> None:
    """Host provisioning owns partition layout; never resize on the handheld."""
    units = rootfs / "usr/lib/systemd/system"
    for name in LEGACY_RESIZE_GATED_UNITS:
        (units / f"{name}.d/10-kiddos-firstboot.conf").unlink(missing_ok=True)
    (units / "kiddos-firstboot-resize.service").unlink(missing_ok=True)
    (units / "kiddos.target.wants/kiddos-firstboot-resize.service").unlink(missing_ok=True)
    (rootfs / "usr/libexec/kiddos-firstboot-resize").unlink(missing_ok=True)
    mask_unit(rootfs, "kiddos-firstboot-resize.service")


def verify_host_provisioned_startup(rootfs: Path) -> None:
    units = rootfs / "usr/lib/systemd/system"
    for name in LEGACY_RESIZE_GATED_UNITS:
        gate = units / f"{name}.d/10-kiddos-firstboot.conf"
        if gate.exists() or gate.is_symlink():
            raise ValueError(f"obsolete on-device resize gate remains: {name}")
    for path in (units / "kiddos-firstboot-resize.service",
                 units / "kiddos.target.wants/kiddos-firstboot-resize.service",
                 rootfs / "usr/libexec/kiddos-firstboot-resize"):
        if path.exists() or path.is_symlink():
            raise ValueError(f"obsolete on-device resize component remains: {path}")
    mask = rootfs / "etc/systemd/system/kiddos-firstboot-resize.service"
    if not mask.is_symlink() or os.readlink(mask) != "/dev/null":
        raise ValueError("legacy on-device resize service is not masked")
    for name in ("kiddos.target", "storage-roms.mount"):
        text = (units / name).read_text(encoding="utf-8")
        if "kiddos-firstboot-resize" in text or "please_resize_me" in text:
            raise ValueError(f"{name} still depends on obsolete first-boot resizing")
    for name in ("kiddos-hardware.service", "kiddos-home.service",
                 "battery.service", "systemd-logind.service"):
        if not (units / "kiddos.target.wants" / name).is_symlink():
            raise ValueError(f"host-provisioned boot is missing enabled unit: {name}")
    if not (units / "local-fs.target.wants/storage-roms.mount").is_symlink():
        raise ValueError("GAMES mount is not started with its actual local-filesystem dependency")
    if not (units / "sysinit.target.wants/kiddos-hardware.service").is_symlink():
        raise ValueError("hardware service is not scheduled alongside early system initialization")
    if not (units / "shutdown.target.wants/kiddos-shutdown-logo.service").is_symlink():
        raise ValueError("KiddOS shutdown logo is not scheduled before system poweroff")
    if not (units / "sysinit.target.wants/kiddos-runtime-integrity.service").is_symlink():
        raise ValueError("runtime integrity is not scheduled with specific storage readiness")


def mask_unit(rootfs: Path, unit: str) -> None:
    target = rootfs / "etc/systemd/system" / unit
    target.parent.mkdir(parents=True, exist_ok=True)
    if target.is_symlink() or target.exists():
        if target.is_dir() and not target.is_symlink():
            shutil.rmtree(target)
        else:
            target.unlink()
    target.symlink_to("/dev/null")


def clear_wants(rootfs: Path, directory: str) -> None:
    path = rootfs / "usr/lib/systemd/system" / directory
    if not path.exists():
        path.mkdir(parents=True)
        return
    for item in path.iterdir():
        if item.is_symlink() or item.is_file():
            item.unlink()
        elif item.is_dir():
            shutil.rmtree(item)


def configure_deferred_swap(rootfs: Path) -> None:
    """Make the stock swapfile helper independent of the early swap target.

    On the stock system tmp.mount is After=swap.target, and local-fs.target
    is After=tmp.mount. Keeping Before=swap.target on a service deferred
    until Home/local-fs creates an ordering cycle and systemd may drop Home.
    Retain the stock swapfile helper and conditions, but activate it only
    through kiddos.target after Home and STORAGE.
    """
    units = rootfs / "usr/lib/systemd/system"
    swap = units / "swap.service"
    (units / "basic.target.wants/swap.service").unlink(missing_ok=True)
    (units / "swap.target.wants/swap.service").unlink(missing_ok=True)
    # These are dependencies, not scalars: a drop-in cannot clear them.
    replace_once(swap, "Before=swap.target shutdown.target\n", "Before=shutdown.target\n")
    replace_once(swap, "Wants=swap.target\n", "")
    replace_once(swap, "WantedBy=basic.target\n", "WantedBy=kiddos.target\n")
    dropin = units / "swap.service.d/20-kiddos-deferred.conf"
    dropin.parent.mkdir(parents=True, exist_ok=True)
    dropin.write_text(
        "[Unit]\nDefaultDependencies=no\nRequiresMountsFor=/storage\n"
        "After=storage.mount local-fs.target kiddos-home.service\n",
        encoding="ascii",
    )


def verify_deferred_swap(rootfs: Path) -> None:
    units = rootfs / "usr/lib/systemd/system"
    swap = units / "swap.service"
    dropins = sorted((units / "swap.service.d").glob("*.conf"))
    for path in [swap, *dropins]:
        for line in path.read_text(encoding="utf-8").splitlines():
            key, separator, value = line.strip().partition("=")
            if separator and key in ("Before", "Wants", "Requires", "Requisite", "BindsTo", "After", "WantedBy") and "swap.target" in value.split():
                raise ValueError(f"deferred swap is coupled to early swap.target: {path}: {line}")
    for target in ("basic.target", "swap.target", "sysinit.target", "local-fs.target"):
        for kind in ("wants", "requires"):
            link = units / f"{target}.{kind}/swap.service"
            if link.exists() or link.is_symlink():
                raise ValueError(f"deferred swap is enabled in early boot: {link}")
    if not (units / "kiddos.target.wants/swap.service").is_symlink():
        raise ValueError("deferred swap is not enabled in KiddOS target")
    if "Before=shutdown.target" not in swap.read_text(encoding="utf-8"):
        raise ValueError("deferred swap lost its shutdown ordering")


def prepare_rootfs(rootfs: Path, storage: Path, games: Path,
                   branding: Path) -> dict:
    install(branding / "kiddos-boot-logo-720.bmp",
            rootfs / "usr/share/bootloader/logo.bmp", 0o644)
    branding_target = rootfs / "usr/share/kiddos-release/branding"
    install(branding / "kiddos-boot-logo-720.png",
            branding_target / "kiddos-boot-logo-720.png", 0o644)
    install(branding / "kiddos-boot-logo-720.bmp",
            branding_target / "kiddos-boot-logo-720.bmp", 0o644)
    runtime_root = rootfs / "usr/share/kiddos-release/runtime"
    old_runtime_root = runtime_root / "roms"
    if old_runtime_root.exists():
        shutil.rmtree(old_runtime_root)
    inventory = runtime_manifest(rootfs)
    install(
        SCRIPT_DIR / "legacy-runtime-v2-inventory.json",
        runtime_root / "legacy-v2-inventory.json", 0o644,
    )
    for source_name, destination in (
        ("kiddos-runtime-integrity.py", "usr/libexec/kiddos-runtime-integrity"),
        ("kiddos-ui-launch", "usr/libexec/kiddos-ui-launch"),
        ("kiddos-boot-diagnostics.py", "usr/libexec/kiddos-boot-diagnostics"),
        ("kiddos_mountinfo.py", "usr/libexec/kiddos_mountinfo.py"),
        ("kiddos-offline-network-recovery.py",
         "usr/libexec/kiddos-offline-network-recovery"),
        ("kiddos-identity.sh", "usr/libexec/kiddos-identity"),
        ("kiddos-wifi-policy.sh", "usr/libexec/kiddos-wifi-policy"),
        ("kiddos-journal-storage.py", "usr/libexec/kiddos-journal-storage"),
    ):
        install(SCRIPT_DIR / "system" / source_name, rootfs / destination, 0o755)

    unit_names = (
        "storage.mount", "storage-roms.mount",
        "kiddos.target", "kiddos-runtime-integrity.service",
        "kiddos-hardware.service", "kiddos-home.service",
        "kiddos-shutdown-logo.service",
        "kiddos-identity.service", "kiddos-wifi-policy.service",
        "kiddos-offline-network-recovery.service",
        "kiddos-storage-sync.service",
        "kiddos-boot-diagnostics.service",
        "kiddos-boot-diagnostics-snapshot.service",
        "kiddos-boot-diagnostics.timer",
        "kiddos-journal-storage.service",
    )
    for name in unit_names:
        install(SCRIPT_DIR / "system" / name,
                rootfs / "usr/lib/systemd/system" / name, 0o644)
    wireless_units = (
        "rpp-wireless-select.service", "rpp-wireless-consume.service",
        "rpp-wireless-health.service", "rpp-wireless-health.timer",
        "rpp-wireless-clean-shutdown.service",
        "10-rpp-wireless-guard.conf",
    )
    for name in wireless_units:
        source = SCRIPT_DIR / "systemd" / name
        if name.endswith(".conf"):
            target = rootfs / "usr/lib/systemd/system/kernel-overlays.service.d" / name
            install(source, target, 0o644)
        else:
            install(source, rootfs / "usr/lib/systemd/system" / name, 0o644)
    wireless_dir = rootfs / "usr/share/kiddos-release/wireless"
    for name in (
        "boot-guard.sh", "consume-overlay.sh", "health-check.sh",
        "clean-shutdown.sh", "device-control.sh",
    ):
        install(SCRIPT_DIR / "wireless" / name, wireless_dir / name, 0o755)
    hc_target = wireless_dir / "health-check.sh"
    hc_text = hc_target.read_text(encoding="utf-8")
    hc_text = re.sub(r"AIRCRACK_SHA=\$\{KIDDOS_HEALTH_AIRCRACK_SHA:-[^}]+\}", f"AIRCRACK_SHA=${{KIDDOS_HEALTH_AIRCRACK_SHA:-{EXPECTED['aircrack']}}}", hc_text)
    hc_text = re.sub(r"AIRCRACK_SRC=\$\{KIDDOS_HEALTH_AIRCRACK_SRC:-[^}]+\}", f"AIRCRACK_SRC=${{KIDDOS_HEALTH_AIRCRACK_SRC:-{AIRCRACK_SRCVERSION}}}", hc_text)
    hc_text = re.sub(r"AIRCRACK_VERSION=\$\{KIDDOS_HEALTH_AIRCRACK_VERSION:-[^}]+\}", f"AIRCRACK_VERSION=${{KIDDOS_HEALTH_AIRCRACK_VERSION:-{AIRCRACK_VERSION}}}", hc_text)
    hc_target.write_text(hc_text, encoding="utf-8")
    runtime_doc = runtime_root / "runtime-inventory.json"
    runtime_doc.parent.mkdir(parents=True, exist_ok=True)
    runtime_doc.write_text(
        json.dumps(inventory, sort_keys=True, separators=(",", ":")) + "\n",
        encoding="utf-8",
    )
    journal_dropin = rootfs / "etc/systemd/journald.conf.d/kiddos-storage.conf"
    journal_dropin.parent.mkdir(parents=True, exist_ok=True)
    journal_dropin.write_text(
        "[Journal]\nStorage=auto\nSystemMaxUse=16M\nRuntimeMaxUse=8M\n"
        "MaxFileSec=1day\nForwardToSyslog=no\n",
        encoding="ascii",
    )

    # Keep stock initialization disabled. KiddOS provisions the compact image
    # with its own checked first-boot partition-expansion transaction.
    for path in (
        rootfs / "usr/bin/autostart.sh",
        rootfs / "usr/bin/startservices.sh",
        rootfs / "usr/bin/userconfig-setup",
        rootfs / "usr/bin/show_splash.sh",
        rootfs / "usr/bin/usercache-setup",
        rootfs / "usr/cache/shadow",
        rootfs / "usr/lib/libreelec/fs-resize",
        rootfs / "usr/lib/systemd/system/fs-resize.service",
        rootfs / "usr/lib/systemd/system/fs-resize.target",
        rootfs / "usr/lib/systemd/system/userconfig.service",
        rootfs / "usr/lib/systemd/system/usercache.service",
        rootfs / "usr/lib/systemd/system/amberelec-autostart.service",
        rootfs / "usr/lib/systemd/system/amberelec.target",
        rootfs / "usr/lib/systemd/system/emustation.service",
        rootfs / "usr/lib/systemd/system/emulationstation.service",
        rootfs / "usr/lib/systemd/system/retroarch.service",
        rootfs / "usr/lib/systemd/system/webui.service",
        rootfs / "usr/lib/systemd/system/volume.service",
    ):
        try:
            path.unlink()
        except FileNotFoundError:
            pass
    shutil.rmtree(rootfs / "usr/lib/systemd/system/amberelec.target.wants",
                  ignore_errors=True)
    shutil.rmtree(rootfs / "usr/share/webui", ignore_errors=True)
    shutil.rmtree(rootfs / "usr/lib/systemd/system/fs-resize.service.d",
                  ignore_errors=True)
    shutil.rmtree(rootfs / "usr/lib/systemd/system/userconfig.service.d",
                  ignore_errors=True)

    masked = (
        "fs-resize.service", "fs-resize.target", "userconfig.service",
        "usercache.service", "amberelec.target", "amberelec-autostart.service",
        "emustation.service", "emulationstation.service", "retroarch.service",
        "webui.service", "volume.service", "pulseaudio.service",
        "lastgame.service",
        "avahi-daemon.service", "smbd.service", "nmbd.service", "wsdd2.service",
        "syncthing.service", "debug-shell.service", "debugconfig.service",
        "fan_control.service", "headphones.service", "joyled.service",
        "adckeys.service", "jslisten.service", "sixaxis@.service",
        "systemd-hwdb-update.service",
    )
    for unit in masked:
        mask_unit(rootfs, unit)
    if (rootfs / "usr/lib/udev/hwdb.d").is_dir():
        run(["systemd-hwdb", "update", "--root", str(rootfs)])
    if (rootfs / "usr/lib/systemd/system/default.target").exists() or \
            (rootfs / "usr/lib/systemd/system/default.target").is_symlink():
        (rootfs / "usr/lib/systemd/system/default.target").unlink()
    (rootfs / "usr/lib/systemd/system/default.target").symlink_to("kiddos.target")

    clear_wants(rootfs, "multi-user.target.wants")
    clear_wants(rootfs, "kiddos.target.wants")
    (rootfs / "usr/lib/systemd/system/basic.target.wants" /
     "kiddos-runtime-integrity.service").unlink(missing_ok=True)
    configure_deferred_swap(rootfs)

    for unit in (
        "swap.service", "battery.service", "systemd-logind.service",
        "kiddos-hardware.service",
        "kiddos-home.service",
        "kiddos-offline-network-recovery.service",
        "rpp-wireless-consume.service",
        "kiddos-storage-sync.service",
        "rpp-wireless-clean-shutdown.service",
        "tmp-assets.mount", "tmp-cores.mount", "tmp-database.mount",
        "tmp-joypads.mount", "tmp-overlays.mount", "tmp-shaders.mount",
    ):
        unit_link(rootfs, "kiddos.target.wants", unit)
    unit_link(rootfs, "sysinit.target.wants", "kiddos-runtime-integrity.service")
    unit_link(rootfs, "sysinit.target.wants", "kiddos-hardware.service")
    unit_link(rootfs, "shutdown.target.wants", "kiddos-shutdown-logo.service")
    unit_link(rootfs, "local-fs.target.wants", "storage.mount")
    unit_link(rootfs, "local-fs.target.wants", "storage-roms.mount")

    # All partitions are created/expanded on the host. Remove legacy device gates.
    remove_legacy_resize(rootfs)
    sysinit = rootfs / "usr/lib/systemd/system/sysinit.target.wants"
    for unit in ("userconfig.service", "usercache.service", "debug-shell.service",
                 "debugconfig.service", "wait-time-sync.service"):
        path = sysinit / unit
        if path.is_symlink() or path.exists():
            path.unlink()
    consume_sysinit_link = rootfs / "usr/lib/systemd/system/sysinit.target.wants/"
    consume_sysinit_link /= "rpp-wireless-consume.service"
    consume_sysinit_link.unlink(missing_ok=True)
    unit_link(rootfs, "sysinit.target.wants", "kiddos-boot-diagnostics.service")
    unit_link(rootfs, "sysinit.target.wants", "kiddos-journal-storage.service")
    unit_link(rootfs, "sysinit.target.wants", "kiddos-boot-diagnostics.timer")
    overlay_requires = rootfs / "usr/lib/systemd/system/kernel-overlays.service.requires"
    overlay_requires.mkdir(parents=True, exist_ok=True)
    link = overlay_requires / "rpp-wireless-select.service"
    if link.is_symlink() or link.exists():
        link.unlink()
    link.symlink_to("../rpp-wireless-select.service")

    # These overlay mounts are platform support for the retained emulator
    # runtime.  Retarget them from AmberELEC's frontend target to KiddOS.
    for name in ("tmp-assets.mount", "tmp-cores.mount", "tmp-database.mount",
                 "tmp-joypads.mount", "tmp-overlays.mount", "tmp-shaders.mount"):
        unit = rootfs / "usr/lib/systemd/system" / name
        replace_once(unit, "WantedBy=amberelec.target\n", "WantedBy=kiddos.target\n")
    battery_unit = rootfs / "usr/lib/systemd/system/battery.service"
    if battery_unit.is_file():
        replace_once(battery_unit, "Before=amberelec.target\n", "Before=kiddos.target\n")
    network_base = rootfs / "usr/lib/systemd/system/network-base.service"
    if network_base.is_file():
        replace_once(
            network_base,
            "After=local-fs.target systemd-tmpfiles-setup.service userconfig.service\n",
            "After=local-fs.target systemd-tmpfiles-setup.service\n",
        )

    # GAMES is formatted at first boot. Retain stock directory-only tmpfiles
    # entries so empty media catalogs are recreated after its mount.

    # SSH host keys are created on the device and persist only in STORAGE.
    ssh_dir = rootfs / "etc/ssh"
    ssh_dir.mkdir(parents=True, exist_ok=True)
    for kind in ("rsa", "ecdsa", "ed25519"):
        for suffix in ("", ".pub"):
            target = ssh_dir / f"ssh_host_{kind}_key{suffix}"
            if target.is_symlink():
                target.unlink()
            elif target.exists():
                raise ValueError(f"stock SYSTEM contains a prebuilt SSH host key: {target.name}")
            target.symlink_to(f"/storage/.cache/ssh/{target.name}")

    connman = rootfs / "var/lib/connman"
    if connman.is_dir():
        for profile in connman.glob("wifi_*"):
            if profile.is_dir() and not profile.is_symlink():
                shutil.rmtree(profile)
            else:
                profile.unlink()

    for connman_root in (storage / ".cache/connman", storage / ".config/connman"):
        if connman_root.is_dir():
            for profile in list(connman_root.iterdir()):
                if profile.is_dir() and not profile.is_symlink():
                    shutil.rmtree(profile)
                else:
                    profile.unlink()

    if (rootfs / "storage/.please_resize_me").exists():
        raise ValueError("the immutable SYSTEM contains the stock resize marker")
    for path in (
        rootfs / "usr/bin/autostart.sh",
        rootfs / "usr/bin/startservices.sh",
        rootfs / "usr/bin/userconfig-setup",
        rootfs / "usr/lib/libreelec/fs-resize",
    ):
        if path.exists():
            raise ValueError(f"stock boot script remains active in SYSTEM: {path}")
    for identity_path in (
        storage / ".cache/systemd-machine-id",
        storage / ".config/kiddos/hostname",
    ):
        if identity_path.exists():
            raise ValueError(f"device-specific identity was included in the image: {identity_path}")
    ssh_cache = storage / ".cache/ssh"
    if any(ssh_cache.iterdir()):
        raise ValueError("prebuilt SSH host keys were included in the image")
    return inventory


def make_mbr(image: Path) -> None:
    with image.open("r+b") as stream:
        mbr = bytearray(stream.read(SECTOR))
        if len(mbr) != SECTOR or mbr[510:512] != b"\x55\xaa":
            raise ValueError("stock boot image has no DOS/MBR signature")
        struct.pack_into("<I", mbr, 440, DISK_ID)
        p1 = mbr[446:462]
        if p1[4] != 0x0C or struct.unpack_from("<II", p1, 8) != (P1_START, P1_SIZE):
            raise ValueError("stock first partition geometry changed")
        p2 = bytearray(mbr[462:478])
        if p2[4] != 0x83 or struct.unpack_from("<I", p2, 8)[0] != P2_START:
            raise ValueError("stock STORAGE partition start changed")
        struct.pack_into("<I", p2, 12, P2_SIZE)
        mbr[462:478] = p2
        p3 = bytearray(16)
        p3[4] = 0x07
        struct.pack_into("<II", p3, 8, P3_START, P3_SIZE)
        mbr[478:494] = p3
        mbr[494:510] = bytes(16)
        stream.seek(0)
        stream.write(mbr)
        stream.flush()
        os.fsync(stream.fileno())


def geometry_check() -> None:
    partitions = ((P1_START, P1_SIZE), (P2_START, P2_SIZE))
    for start, size in partitions:
        if start % 2048:
            raise ValueError(f"partition start is not 1 MiB aligned: {start}")
        if size <= 0:
            raise ValueError("compact partition has no sectors")
    if P1_START + P1_SIZE != P2_START:
        raise ValueError("the boot and STORAGE partitions must be contiguous")
    if P2_START + P2_SIZE >= P3_START:
        raise ValueError("the reserved STORAGE/GAMES alignment gap is missing")
    if (P2_START + EXPANDED_P2_SIZE) != P3_START - 32767:
        raise ValueError("first-boot STORAGE growth no longer preserves the GAMES start")
    if MIN_CARD_BYTES != (P3_START + MIN_GAMES_SECTORS) * SECTOR:
        raise ValueError("minimum expandable card capacity is inconsistent")


def copy_partition(image: Path, source: Path, start_sector: int) -> None:
    offset = start_sector * SECTOR
    run([
        "dd", f"if={source}", f"of={image}", "bs=4M",
        f"seek={offset}", "oflag=seek_bytes", "conv=notrunc,sparse", "status=none",
    ])


def extract_partition(image: Path, target: Path, start_sector: int,
                      sector_count: int) -> None:
    run([
        "dd", f"if={image}", f"of={target}", "bs=4M",
        f"skip={start_sector * SECTOR}", f"count={sector_count * SECTOR}",
        "iflag=skip_bytes,count_bytes", "status=none",
    ])


def hash_region(image: Path, offset: int, length: int) -> str:
    digest = hashlib.sha256()
    remaining = length
    with image.open("rb") as stream:
        stream.seek(offset)
        while remaining:
            block = stream.read(min(1024 * 1024, remaining))
            if not block:
                raise ValueError(f"short read from image region {offset}:{length}")
            digest.update(block)
            remaining -= len(block)
    return digest.hexdigest()


def debugfs_read(image: Path, command: str) -> tuple[str, str, int]:
    result = subprocess.run(
        ["debugfs", "-R", command, str(image)], check=False,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=15,
    )
    return result.stdout, result.stderr, result.returncode


def debugfs_root_owned(output: str) -> bool:
    return re.search(r"\bUser:\s+0\s+Group:\s+0\b", output) is not None


def validate_units(rootfs: Path) -> None:
    shutdown_unit = rootfs / "usr/lib/systemd/system/kiddos-shutdown-logo.service"
    expected_shutdown_unit = SCRIPT_DIR / "system" / "kiddos-shutdown-logo.service"
    if not shutdown_unit.is_file() or shutdown_unit.read_bytes() != expected_shutdown_unit.read_bytes():
        raise ValueError("assembled shutdown branding service differs from its reviewed unit")
    shutdown_logo = rootfs / "usr/share/kiddos-release/branding/kiddos-boot-logo-720.png"
    if not shutdown_logo.is_file():
        raise ValueError("assembled SYSTEM lacks the native-size KiddOS shutdown logo")
    names = (
        "storage.mount", "storage-roms.mount",
        "kiddos.target", "kiddos-runtime-integrity.service",
        "kiddos-hardware.service", "kiddos-home.service",
        "kiddos-shutdown-logo.service",
        "kiddos-identity.service", "kiddos-wifi-policy.service",
        "kiddos-offline-network-recovery.service",
        "kiddos-storage-sync.service", "kiddos-journal-storage.service",
        "kiddos-boot-diagnostics.service",
        "kiddos-boot-diagnostics-snapshot.service",
        "kiddos-boot-diagnostics.timer",
        "rpp-wireless-select.service", "rpp-wireless-consume.service",
        "rpp-wireless-health.service", "rpp-wireless-health.timer",
        "rpp-wireless-clean-shutdown.service", "tmp-cores.mount",
        "tmp-joypads.mount", "tmp-assets.mount", "tmp-overlays.mount",
        "tmp-shaders.mount", "tmp-database.mount", "tmp.mount",
        "swap.service", "swap.target", "default.target",
    )
    paths = [rootfs / "usr/lib/systemd/system" / name for name in names]
    paths.extend([
        rootfs / "usr/lib/systemd/system" / "multi-user.target",
        rootfs / "usr/lib/systemd/system" / "sysinit.target",
        rootfs / "usr/lib/systemd/system" / "shutdown.target",
        rootfs / "usr/lib/systemd/system" / "systemd-journal-flush.service",
    ])
    direct_runtime = (
        rootfs / "usr/libexec/kiddos-ui-launch",
        rootfs / "usr/bin/kiddos-ui",
        rootfs / "usr/libexec/kiddos/retropixel-server",
        rootfs / "usr/libexec/kiddos/wifi-helper",
    )
    if any(path.is_symlink() or not path.is_file() or not os.access(path, os.X_OK)
           for path in direct_runtime):
        raise ValueError("assembled SYSTEM lacks an executable direct runtime component")
    home_unit = (rootfs / "usr/lib/systemd/system/kiddos-home.service").read_text()
    hardware_unit = (rootfs / "usr/lib/systemd/system/kiddos-hardware.service").read_text()
    if "/usr/libexec/kiddos-ui-launch" not in home_unit or \
            "/storage/roms/.kiddos/kiddos-ui" in home_unit or \
            "/usr/libexec/kiddos/retropixel-server --apply" not in hardware_unit or \
            "/storage/roms/.kiddos/retropixel-server" in hardware_unit:
        raise ValueError("KiddOS services do not execute their SYSTEM runtime components")
    try:
        output = run(["systemd-analyze", "verify", "--man=no", f"--root={rootfs}", *paths], capture=True)
        if re.search(r"ordering cycle|deleted to break|transaction order is cyclic", output, re.IGNORECASE):
            raise ValueError(f"systemd attempted to break a startup ordering cycle:\n{output}")
    except subprocess.CalledProcessError as exc:
        raise ValueError(f"systemd-analyze verify failed:\n{exc.stdout}") from exc


def prepare_filesystems(rootfs: Path, storage: Path, games: Path,
                        build: Path) -> tuple[Path, Path]:
    games_raw = build / "games.exfat"
    storage_raw = build / "storage.ext4"
    storage_bytes = P2_SIZE * SECTOR
    games_bytes = GAMES_TEMPLATE_BYTES
    # Fixed 3-partition build: omit .please_resize_me so first boot starts immediately.
    storage_bytes_used = sum(path.stat().st_size for path in storage.rglob("*") if path.is_file())
    if storage_bytes_used > storage_bytes * 0.75:
        raise ValueError(f"STORAGE defaults use too much of the fixed partition: {storage_bytes_used} bytes")
    with storage_raw.open("wb") as stream:
        stream.truncate(storage_bytes)
    with games_raw.open("wb") as stream:
        stream.truncate(games_bytes)
    fake_time = str(SOURCE_DATE_EPOCH)
    # Keep fakeroot's ownership map across the formatter invocation.
    state = build / "fakeroot.state"
    run(["fakeroot", "-s", state, "--", "chown", "-hR", "0:0", storage])
    env = os.environ.copy()
    env["E2FSPROGS_FAKE_TIME"] = fake_time
    protected_shadow = storage / ".cache/shadow"
    if not protected_shadow.is_file() or stat.S_IMODE(protected_shadow.stat().st_mode) != 0:
        raise ValueError("protected STORAGE shadow default must be a mode-0000 regular file")
    protected_shadow.chmod(0o400)
    try:
        shadow_contents = protected_shadow.read_bytes()
        run([
            "fakeroot", "-i", state, "--", "mkfs.ext4", "-F", "-q",
            "-b", "4096", "-L", STORAGE_LABEL, "-U", STORAGE_UUID,
            "-O", "^orphan_file,^64bit,^metadata_csum_seed",
            "-E", "lazy_itable_init=0,lazy_journal_init=0,hash_seed=00000000-0000-0000-0000-000000000001",
            "-d", storage, storage_raw,
        ], env=env)
    finally:
        protected_shadow.chmod(0o000)
    # e2fsprogs must read the protected source while copying it into the
    # offline image. Restore its original mode in EXT4 metadata after writing.
    run(["debugfs", "-w", "-R", "sif /.cache/shadow mode 0100000", storage_raw])
    copied_shadow, shadow_error, shadow_status = debugfs_read(
        storage_raw, "cat /.cache/shadow"
    )
    if shadow_status != 0 or copied_shadow.encode("utf-8") != shadow_contents:
        raise ValueError(f"protected STORAGE shadow content failed assembled read-back: {shadow_error.strip()}")
    run([
        "mkfs.exfat", "-L", f"KIDDOS{os.getpid():x}"[:11], "-U", GAMES_GUID,
        "-s", "512", "-c", "128K", games_raw,
    ])
    populate_games_filesystem(games_raw, games, build)
    normalize_exfat_timestamps(games_raw, SOURCE_DATE_EPOCH)
    run(["exfatlabel", games_raw, GAMES_LABEL])
    verify_games_inventory(games_raw, games, build)
    return storage_raw, games_raw


def mounted_path(device: str) -> Path | None:
    result = subprocess.run(
        ["findmnt", "-n", "-o", "TARGET", "--source", device],
        check=False, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        text=True, timeout=3,
    )
    target = result.stdout.strip()
    return Path(target) if result.returncode == 0 and target else None


def loop_mount(image: Path, *, read_only: bool = False) -> tuple[str, Path]:
    args = ["udisksctl", "loop-setup", "--file", image,
            "--no-user-interaction", "--no-partition-scan"]
    if read_only:
        args.append("--read-only")
    output = run(args, capture=True)
    match = re.search(r"(/dev/loop[0-9]+)", output)
    if not match:
        raise ValueError(f"UDisks did not return a loop device for {image}")
    device = match.group(1)
    backfile = run(["losetup", "--noheadings", "--output", "BACK-FILE", device],
                   capture=True).strip()
    if Path(backfile).resolve() != image.resolve():
        raise ValueError(f"loop device {device} is backed by an unexpected file: {backfile}")

    target = None
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        target = mounted_path(device)
        if target is not None:
            break
        time.sleep(0.2)
    if target is None:
        try:
            run(["udisksctl", "mount", "--block-device", device,
                 "--no-user-interaction"], capture=True)
        except subprocess.CalledProcessError:
            pass
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            target = mounted_path(device)
            if target is not None:
                break
            time.sleep(0.2)
    if target is None:
        raise ValueError(f"UDisks could not mount the generated exFAT image: {device}")
    filesystem = run(["findmnt", "-n", "-o", "FSTYPE", "--source", device],
                     capture=True).strip().lower()
    if filesystem != "exfat":
        raise ValueError(f"generated GAMES loop mounted with an unexpected filesystem: {filesystem}")
    return device, target


def unmount_loop(device: str) -> None:
    if mounted_path(device) is None:
        return
    result = subprocess.run(
        ["udisksctl", "unmount", "--block-device", device, "--no-user-interaction"],
        check=False, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        text=True, timeout=20,
    )
    if mounted_path(device) is not None:
        raise ValueError(f"generated exFAT loop could not be unmounted: {result.stdout.strip()}")


def populate_games_filesystem(games_raw: Path, games: Path, build: Path) -> None:
    device, mountpoint = loop_mount(games_raw)
    try:
        if any(mountpoint.iterdir()):
            raise ValueError("newly formatted GAMES filesystem is not empty")
        sources = sorted(games.rglob("*"), key=lambda path: path.relative_to(games).as_posix())
        for source in sources:
            target = mountpoint / source.relative_to(games)
            if source.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            elif source.is_file() and not source.is_symlink():
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, target)
            else:
                raise ValueError(f"unsupported GAMES source entry: {source}")

        for name in (
            "gb", "gbc", "gba", "arcade", "snes", "genesis", "megadrive",
            "nes", "ngp", "ngpc", "movies", "music", "tvshows",
        ):
            folder = mountpoint / name
            if not folder.is_dir() or any(folder.iterdir()):
                raise ValueError(f"empty catalog default is invalid: {folder}")
        if any((mountpoint / "gamedata/retroarch").iterdir()):
            raise ValueError("GAMES contains personal RetroArch media or settings")
        for relative in (".kiddos/kiddos-ui", ".kiddos/retropixel-server",
                         ".kiddos/wifi_helper.py", ".kiddos/cores/gambatte_libretro.so",
                         ".kiddos/libkiddos-system-overlay.so",
                         ".kiddos-ui-assets"):
            if (mountpoint / relative).exists():
                raise ValueError(f"GAMES contains an obsolete factory runtime duplicate: {relative}")
        if not (mountpoint / ".kiddos").is_dir():
            raise ValueError("GAMES lost the legacy KiddOS card marker directory")
        options = run(
            ["findmnt", "-rn", "-o", "OPTIONS", "--target", mountpoint], capture=True
        ).strip().split(",")
        if "noexec" in options:
            raise ValueError("GAMES filesystem is mounted noexec")
        for source in sorted(games.rglob("*")):
            if not source.is_file():
                continue
            relative = source.relative_to(games)
            actual = mountpoint / relative
            if actual.stat().st_size != source.stat().st_size or sha256(actual) != sha256(source):
                raise ValueError(f"GAMES filesystem copy differs from its pristine source: {relative}")
        expected = {path.relative_to(games).as_posix() for path in games.rglob("*")}
        actual = {path.relative_to(mountpoint).as_posix() for path in mountpoint.rglob("*")}
        if expected != actual:
            raise ValueError(f"GAMES filesystem tree differs: missing={expected - actual}, extra={actual - expected}")
    finally:
        unmount_loop(device)


def exfat_entry_set_positions(raw: Path) -> list[tuple[int, int]]:
    output = run(["dump.exfat", "-r", "--scan-dir=/", raw], capture=True)
    lines = output.splitlines()
    positions = []
    for index, line in enumerate(lines):
        if "File Directory Entry" not in line:
            continue
        block = "\n".join(lines[index:index + 8])
        position = re.search(r"Position:\s+0x([0-9A-Fa-f]+)", block)
        count = re.search(r"SecondaryCount:\s+(\d+)", block)
        if position is None or count is None:
            raise ValueError("dump.exfat output lacks a directory entry position/count")
        positions.append((int(position.group(1), 16), int(count.group(1))))
    if not positions:
        raise ValueError("GAMES exFAT contains no file or directory entries")
    if len({position for position, _ in positions}) != len(positions):
        raise ValueError("GAMES exFAT contains duplicate directory entry positions")
    return positions


def normalize_exfat_timestamps(raw: Path, epoch: int) -> None:
    timestamp = time.gmtime(epoch)
    if not 1980 <= timestamp.tm_year <= 2107:
        raise ValueError("SOURCE_DATE_EPOCH falls outside the exFAT date range")
    date_value = ((timestamp.tm_year - 1980) << 9) | (timestamp.tm_mon << 5) | timestamp.tm_mday
    time_value = (timestamp.tm_hour << 11) | (timestamp.tm_min << 5) | (timestamp.tm_sec // 2)
    entries = exfat_entry_set_positions(raw)
    with raw.open("r+b", buffering=0) as stream:
        for position, secondary_count in entries:
            length = (secondary_count + 1) * 32
            stream.seek(position)
            data = bytearray(stream.read(length))
            if len(data) != length or data[0] != 0x85:
                raise ValueError(f"invalid exFAT file entry set at byte {position}")
            # exFAT stores three DOS timestamps in each primary file entry.
            for offset in (8, 12, 16):
                struct.pack_into("<I", data, offset, (date_value << 16) | time_value)
            data[20:22] = bytes(2)
            data[22:25] = bytes((0x80, 0x80, 0x80))
            checksum = 0
            for index, value in enumerate(data):
                if index in (2, 3):
                    continue
                checksum = ((checksum & 1) << 15) | (checksum >> 1)
                checksum = (checksum + value) & 0xFFFF
            struct.pack_into("<H", data, 2, checksum)
            stream.seek(position)
            if stream.write(data) != length:
                raise ValueError("short write while normalizing exFAT timestamps")
        stream.flush()
        os.fsync(stream.fileno())


def verify_empty_entertainment_categories(games_tree: Path) -> None:
    for name in (
        "gb", "gbc", "gba", "arcade", "snes", "genesis", "megadrive",
        "nes", "ngp", "ngpc", "movies", "music", "tvshows",
    ):
        directory = games_tree / name
        if not directory.is_dir() or any(directory.iterdir()):
            raise ValueError(f"GAMES factory template contains entertainment content under {name}")


def verify_games_inventory(games_raw: Path, games_tree: Path, build: Path) -> None:
    verify_empty_entertainment_categories(games_tree)
    run(["fsck.exfat", "-n", games_raw])
    output = run(["dump.exfat", "-r", "--scan-dir=/", games_raw], capture=True)
    for name in (
        "gb", "gbc", "gba", "arcade", "snes", "genesis", "megadrive",
        "nes", "ngp", "ngpc", "movies", "music", "tvshows", "gamedata",
        ".kiddos",
    ):
        if f"Path: /{name}" not in output:
            raise ValueError(f"GAMES exFAT inventory lacks the required path: {name}")
    if ("kiddos-ui" in output or "retropixel-server" in output or
            "libkiddos-system-overlay.so" in output or
            ".kiddos-ui-assets" in output):
        raise ValueError("GAMES exFAT still contains duplicated immutable KiddOS runtime files")
    if "KIDDOSFACTORY" in output:
        raise ValueError("temporary exFAT volume label remains in the production GAMES filesystem")


def with_loglevel(config: bytes, *, nosplash: bool = False) -> bytes:
    lines = config.splitlines(keepends=True)
    indexes = [index for index, line in enumerate(lines) if line.startswith(b"  APPEND ")]
    if len(indexes) != 1:
        raise ValueError(f"expected one extlinux APPEND line, found {len(indexes)}")
    index = indexes[0]
    tokens = lines[index].split()
    if b"nofsck" in tokens:
        raise ValueError("selected extlinux config disables filesystem integrity checking")
    if nosplash and b"nosplash" in tokens:
        raise ValueError("selected extlinux config already contains nosplash")
    body_tokens = [token for token in tokens if not token.startswith(b"loglevel=")]
    if b"loglevel=4" not in body_tokens:
        body_tokens.append(b"loglevel=4")
    if nosplash:
        body_tokens.append(b"nosplash")
    ending = b"\r\n" if lines[index].endswith(b"\r\n") else \
        b"\n" if lines[index].endswith(b"\n") else b""
    lines[index] = b"  APPEND " + b" ".join(body_tokens[1:]) + ending
    return b"".join(lines)


def with_dtb_loglevel(dts: bytes) -> bytes:
    text = dts.decode("utf-8")
    pattern = re.compile(r'(?m)^([ \t]*bootargs[ \t]*=[ \t]*)"([^"\\\n]*)";[ \t]*$')
    matches = list(pattern.finditer(text))
    if len(matches) != 1:
        raise ValueError(f"expected one plain DTS bootargs property, found {len(matches)}")
    match = matches[0]
    tokens = match.group(2).split()
    tokens = [token for token in tokens if not token.startswith("loglevel=")]
    tokens.append("loglevel=4")
    replacement = match.group(1) + '"' + " ".join(tokens) + '";'
    return (text[:match.start()] + replacement + text[match.end():]).encode("utf-8")


def with_dtb_logo_profile(dts: bytes, profile: str) -> bytes:
    settings = LOGO_PROFILES.get(profile)
    if settings is None:
        raise ValueError(f"unknown boot logo profile: {profile}")
    text = dts.decode("utf-8")
    route = re.search(r"(?m)^([ \t]*route_dsi:\s*route-dsi\s*\{)(.*?)(\n[ \t]*\};)",
                      text, re.S)
    if route is None:
        raise ValueError("DTB has no recognized active DSI route_dsi node")
    body = route.group(2)
    for key, enabled, filename in (
        ("logo,uboot", settings["uboot"], "logo.bmp"),
        ("logo,kernel", settings["kernel"], "logo_kernel.bmp"),
    ):
        pattern = re.compile(rf"(?m)^([ \t]*){re.escape(key)}[ \t]*=[ \t]*\"[^\"\n]*\";[ \t]*\n?")
        matches = list(pattern.finditer(body))
        if len(matches) > 1:
            raise ValueError(f"DSI route contains duplicate {key} properties")
        if enabled:
            property_line = f'{matches[0].group(1) if matches else "                "}{key} = "{filename}";\n'
            if matches:
                body = body[:matches[0].start()] + property_line + body[matches[0].end():]
            else:
                body += property_line
        elif matches:
            body = body[:matches[0].start()] + body[matches[0].end():]
    return (text[:route.start(2)] + body + text[route.end(2):]).encode("utf-8")


def validate_logo_dtb(dts: bytes, profile: str = "both") -> None:
    settings = LOGO_PROFILES.get(profile)
    if settings is None:
        raise ValueError(f"unknown boot logo profile: {profile}")
    text = dts.decode("utf-8")
    route = re.search(r"route_dsi:\s*route-dsi\s*\{(.*?)\n\s*\};", text, re.S)
    panel = re.search(r"panel@0\s*\{(.*?)\n\s*\};", text, re.S)
    if not route or "logo,rotate = <0x03>;" not in route.group(1):
        raise ValueError("DSI route no longer preserves the validated display rotation")
    for key, enabled, filename in (
        ("logo,uboot", settings["uboot"], "logo.bmp"),
        ("logo,kernel", settings["kernel"], "logo_kernel.bmp"),
    ):
        property_value = re.search(rf'{re.escape(key)} = "([^\"]*)";', route.group(1))
        if enabled and (property_value is None or property_value.group(1) != filename):
            raise ValueError(f"DSI route does not name the expected {key} file")
        if not enabled and property_value is not None:
            raise ValueError(f"DSI route unexpectedly enables {key}")
    if not panel or "hactive = <0x2d0>;" not in panel.group(1) or \
            "vactive = <0x2d0>;" not in panel.group(1):
        raise ValueError("accepted DSI panel is not the native 720x720 mode")


def _dts_node_bounds(text: str, declaration: str) -> tuple[int, int]:
    match = re.search(rf"(?m)^\s*{declaration}\s*\{{", text)
    if not match:
        raise ValueError(f"device tree node not found: {declaration}")
    opening = text.find("{", match.start(), match.end())
    depth = 0
    in_string = False
    escaped = False
    for index in range(opening, len(text)):
        char = text[index]
        if in_string:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                in_string = False
            continue
        if char == '"':
            in_string = True
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return opening, index + 1
    raise ValueError(f"unterminated device tree node: {declaration}")


def with_usb_vbus_keep_on(dts: bytes) -> bytes:
    """Keep USB host VBUS independent of DRM panel power transitions.

    The pinned 4.4.189 panel driver owns vcc5v_en_gpio and drives that line
    low in panel_simple_unprepare(). On the RPP board it is GPIO3 line 19
    (GPIO 115), which is high whenever the USB Wi-Fi adapter is enumerated.
    Transfer ownership to a GPIO hog so display modesets cannot remove VBUS.
    """
    text = dts.decode("utf-8")
    panel_open, panel_end = _dts_node_bounds(text, r"panel@0")
    panel = text[panel_open:panel_end]
    property_pattern = re.compile(
        r"(?m)^\s*vcc5v_en_gpio\s*=\s*<\s*0x97\s+0x13\s+0x01\s*>;\s*$"
    )
    panel_without_vbus, removed = property_pattern.subn("", panel)
    if removed != 1:
        raise ValueError(
            "expected exactly one pinned panel vcc5v_en_gpio mapping to GPIO3 line 19"
        )
    text = text[:panel_open] + panel_without_vbus + text[panel_end:]

    gpio_open, gpio_end = _dts_node_bounds(
        text, r"(?:gpio3:\s*)?gpio3@ff270000"
    )
    gpio = text[gpio_open:gpio_end]
    if "kiddos-usb-host-vbus" in gpio:
        raise ValueError("USB host VBUS GPIO hog is already present")
    hog = (
        "\n\t\t\tusb-host-vbus {\n"
        "\t\t\t\tgpio-hog;\n"
        "\t\t\t\tgpios = <0x13 0x00>;\n"
        "\t\t\t\toutput-high;\n"
        "\t\t\t\tline-name = \"kiddos-usb-host-vbus\";\n"
        "\t\t\t};\n"
    )
    text = text[:gpio_end - 1] + hog + text[gpio_end - 1:]
    return text.encode("utf-8")


def validate_usb_vbus_dtb(dts: bytes) -> None:
    text = dts.decode("utf-8")
    panel_open, panel_end = _dts_node_bounds(text, r"panel@0")
    panel = text[panel_open:panel_end]
    if re.search(r"(?m)^\s*vcc5v_en_gpio\s*=", panel):
        raise ValueError("DRM panel still owns the USB host VBUS GPIO")
    gpio_open, gpio_end = _dts_node_bounds(
        text, r"(?:gpio3:\s*)?gpio3@ff270000"
    )
    gpio = text[gpio_open:gpio_end]
    expected = (
        "usb-host-vbus {", "gpio-hog;", "gpios = <0x13 0x00>;",
        "output-high;", 'line-name = "kiddos-usb-host-vbus";',
    )
    if not all(item in gpio for item in expected):
        raise ValueError("GPIO3 line 19 lacks the expected always-high USB VBUS hog")


def derive_dtb(source: Path, output: Path, work: Path, logo_profile: str = "both") -> None:
    require_hash(source, "dtb")
    dts = work / "bootargs.dts"
    adjusted = work / "bootargs-loglevel.dts"
    run(["dtc", "-I", "dtb", "-O", "dts", "-o", dts, source])
    logo_adjusted = with_dtb_logo_profile(dts.read_bytes(), logo_profile)
    wireless_adjusted = with_usb_vbus_keep_on(logo_adjusted)
    adjusted.write_bytes(with_dtb_loglevel(wireless_adjusted))
    run(["dtc", "-I", "dts", "-O", "dtb", "-o", output, adjusted])
    checked_dts = work / "bootargs-loglevel-checked.dts"
    run(["dtc", "-I", "dtb", "-O", "dts", "-o", checked_dts, output])
    validate_usb_vbus_dtb(checked_dts.read_bytes())
    require_hash(source, "dtb")


def check_boot_config(image: Path, stock: Path, build: Path,
                      mtools_config: Path, branding: Path,
                      logo_profile: str = "both") -> dict[str, str]:
    profile = LOGO_PROFILES[logo_profile]
    entries = (
        "rppocket-uboot.dtb", "boot.ini",
        "extlinux/extlinux.conf", "extlinux/rppocket-uboot.dtb.conf",
    )
    for name in entries:
        out = build / "boot-file"
        old = build / "stock-boot-file"
        out.unlink(missing_ok=True)
        old.unlink(missing_ok=True)
        mtools_run(["mcopy", f"a:{name}", out], mtools_config,
                   {"a": (image, SYSTEM_OFFSET)})
        mtools_run(["mcopy", f"b:{name}", old], mtools_config,
                   {"b": (stock, SYSTEM_OFFSET)})
        if out.read_bytes() != old.read_bytes():
            raise ValueError(f"boot configuration or stock kernel changed: {name}")
    selected_config = f"extlinux/{DTB_NAME}.conf"
    final_config = build / "boot-selected.conf"
    stock_config = build / "stock-boot-selected.conf"
    mtools_run(["mcopy", f"a:{selected_config}", final_config], mtools_config,
               {"a": (image, SYSTEM_OFFSET)})
    mtools_run(["mcopy", f"b:{selected_config}", stock_config], mtools_config,
               {"b": (stock, SYSTEM_OFFSET)})
    expected_config = with_loglevel(
        stock_config.read_bytes(), nosplash=not profile["initramfs"])
    if final_config.read_bytes() != expected_config:
        raise ValueError("selected Extlinux config differs from stock outside the logo profile and loglevel=4")
    actual_dtb = build / "accepted-dtb"
    mtools_run(["mcopy", f"a:{DTB_NAME}", actual_dtb], mtools_config,
               {"a": (image, SYSTEM_OFFSET)})
    expected_dtb = build / "accepted-dtb.expected"
    derive_dtb(DTB, expected_dtb, build, logo_profile)
    if actual_dtb.read_bytes() != expected_dtb.read_bytes():
        raise ValueError("installed DTB differs from reproducible vendor DTB plus loglevel=4")
    logo_dts = build / "logo-route.dts"
    run(["dtc", "-I", "dtb", "-O", "dts", "-o", logo_dts, actual_dtb])
    validate_logo_dtb(logo_dts.read_bytes(), logo_profile)
    original_kernel = build / "KERNEL.original"
    final_kernel = build / "KERNEL.final"
    for image_path, target in ((stock, original_kernel), (image, final_kernel)):
        target.unlink(missing_ok=True)
        mtools_run(["mcopy", f"{'b' if image_path == stock else 'a'}:KERNEL", target],
                   mtools_config,
                   {"b" if image_path == stock else "a": (image_path, SYSTEM_OFFSET)})
    original_bytes = original_kernel.read_bytes()
    final_bytes = final_kernel.read_bytes()
    require_hash(original_kernel, "kernel")
    if final_bytes != original_bytes:
        raise ValueError("installed KERNEL is not byte-for-byte identical to the verified stock KERNEL")
    kernel_md5 = mtools_run(["mtype", "a:KERNEL.md5"], mtools_config,
                            {"a": (image, SYSTEM_OFFSET)}, capture=True).strip()
    expected_kernel_md5 = hashlib.md5(final_bytes).hexdigest() + "  target/KERNEL"
    if kernel_md5 != expected_kernel_md5:
        raise ValueError("KERNEL.md5 does not match the installed stock KERNEL")
    def read_optional(name: str) -> Path | None:
        target = build / f"optional-{name}"
        target.unlink(missing_ok=True)
        try:
            mtools_run(["mcopy", f"a:{name}", target], mtools_config,
                       {"a": (image, SYSTEM_OFFSET)})
        except subprocess.CalledProcessError:
            target.unlink(missing_ok=True)
            return None
        return target

    expected_logo = (branding / "kiddos-boot-logo-720.bmp").read_bytes()
    for name, enabled, description in (
        ("logo.bmp", profile["uboot"], "U-Boot"),
        ("logo_kernel.bmp", profile["kernel"], "kernel handoff"),
    ):
        asset = read_optional(name)
        if enabled and (asset is None or asset.read_bytes() != expected_logo):
            raise ValueError(f"{description} logo is missing or differs from KiddOS branding")
        if not enabled and asset is not None:
            raise ValueError(f"disabled {description} logo remains on RETROPIXEL")
    post_sysroot = read_optional("post-sysroot.sh")
    if profile["initramfs"] and (post_sysroot is None or
                                  post_sysroot.read_bytes() != (SCRIPT_DIR / "post-sysroot.sh").read_bytes()):
        raise ValueError("initramfs splash override differs from the approved KiddOS logo hook")
    if not profile["initramfs"] and post_sysroot is not None:
        raise ValueError("post-sysroot logo override remains in a profile with initramfs splash disabled")
    for name in ("extlinux/extlinux.conf", f"extlinux/{DTB_NAME}.conf"):
        path = build / "boot-file"
        path.unlink(missing_ok=True)
        mtools_run(["mcopy", f"a:{name}", path], mtools_config,
                   {"a": (image, SYSTEM_OFFSET)})
        contents = path.read_bytes()
        text_contents = contents.decode("utf-8", errors="replace")
        if f"boot=UUID={BOOT_UUID}" not in text_contents or \
                f"disk=UUID={STORAGE_UUID}" not in text_contents:
            raise ValueError(f"boot command line does not reference the prebuilt UUIDs: {name}")
        if name == f"extlinux/{DTB_NAME}.conf" and "loglevel=4" not in text_contents:
            raise ValueError("selected Extlinux command line lacks loglevel=4")
    system_md5 = mtools_run(["mtype", "a:SYSTEM.MD5"], mtools_config,
                            {"a": (image, SYSTEM_OFFSET)}, capture=True).strip()
    system = build / "SYSTEM.verify.squashfs"
    system.unlink(missing_ok=True)
    mtools_run(["mcopy", "a:SYSTEM", system], mtools_config,
               {"a": (image, SYSTEM_OFFSET)})
    if system.stat().st_size < 512 * 1024 * 1024:
        raise ValueError("extracted SYSTEM is unexpectedly small after FAT copy")
    digest = hashlib.md5(system.read_bytes()).hexdigest()
    if system_md5 != f"{digest}  target/SYSTEM":
        raise ValueError("SYSTEM.md5 does not match the installed SYSTEM")
    run(["unsquashfs", "-s", system])
    for name in ("rppocket-uboot.dtb", "boot.ini"):
        old, new = build / "stock-boot-file", build / "final-boot-file"
        old.unlink(missing_ok=True)
        new.unlink(missing_ok=True)
        mtools_run(["mcopy", f"b:{name}", old], mtools_config,
                   {"b": (stock, SYSTEM_OFFSET)})
        mtools_run(["mcopy", f"a:{name}", new], mtools_config,
                   {"a": (image, SYSTEM_OFFSET)})
        if old.read_bytes() != new.read_bytes():
            raise ValueError(f"unrelated boot file changed: {name}")
    return {
        "kernel": sha256(final_kernel),
        "system": sha256(system),
        "boot_dtb": sha256(actual_dtb),
    }


def verify_ext4_features(storage_raw: Path) -> None:
    report = run(["dumpe2fs", "-h", storage_raw], capture=True)
    match = re.search(r"^Filesystem features:\s*(.+)$", report, re.MULTILINE)
    if match is None:
        raise ValueError("STORAGE ext4 feature inventory is missing")
    actual = frozenset(match.group(1).split())
    if actual != STORAGE_EXT4_FEATURES:
        raise ValueError(
            "STORAGE ext4 features differ from the retained stock checker baseline: "
            f"unexpected={sorted(actual - STORAGE_EXT4_FEATURES)} "
            f"missing={sorted(STORAGE_EXT4_FEATURES - actual)}"
        )


def verify_filesystem_metadata(storage_raw: Path, games_raw: Path) -> tuple[str, str]:
    storage_id = run(["blkid", "-p", "-o", "export", storage_raw], capture=True)
    games_id = run(["blkid", "-p", "-o", "export", games_raw], capture=True)
    storage_values = dict(line.split("=", 1) for line in storage_id.splitlines() if "=" in line)
    games_values = dict(line.split("=", 1) for line in games_id.splitlines() if "=" in line)
    if (storage_values.get("TYPE"), storage_values.get("LABEL"), storage_values.get("UUID")) != \
            ("ext4", STORAGE_LABEL, STORAGE_UUID):
        raise ValueError(f"STORAGE UUID/label/type mismatch: {storage_values}")
    verify_ext4_features(storage_raw)
    if (games_values.get("TYPE"), games_values.get("LABEL")) != ("exfat", GAMES_LABEL):
        raise ValueError(f"GAMES GUID/label/type mismatch: {games_values}")
    if re.fullmatch(r"[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}", games_values.get("UUID", "")) is None:
        raise ValueError(f"GAMES exFAT volume serial is malformed: {games_values}")
    guid_report = run(["dump.exfat", "-r", "--scan-dir=/", games_raw], capture=True)
    match = re.search(r"VolumeGuid:\s*([0-9A-Fa-f]{32})", guid_report)
    if match is None:
        raise ValueError("GAMES exFAT filesystem does not expose its volume GUID")
    actual_guid = str(uuid.UUID(bytes_le=bytes.fromhex(match.group(1))))
    if actual_guid != GAMES_GUID:
        raise ValueError(f"GAMES exFAT volume GUID mismatch: {actual_guid}")
    run(["e2fsck", "-fn", storage_raw])
    run(["fsck.exfat", "-n", games_raw])
    return storage_values["UUID"], actual_guid


def verify_ext4_ownership(storage_raw: Path) -> None:
    for path in ("/", "/.config/kiddos", "/.config/kiddos/wifi-enabled.conf",
                 "/.cache/shadow", "/.cache/ssh"):
        output = run(["debugfs", "-R", f"stat {path}", storage_raw], capture=True)
        if not debugfs_root_owned(output):
            raise ValueError(f"STORAGE path is not root-owned: {path}")
    mode = run([
        "debugfs", "-R", "stat /.config/kiddos/wifi-enabled.conf", storage_raw,
    ], capture=True)
    if "Mode:  0600" not in mode:
        raise ValueError("factory Wi-Fi preference does not have mode 0600")
    shadow = run(["debugfs", "-R", "stat /.cache/shadow", storage_raw], capture=True)
    if "Mode:  0000" not in shadow:
        raise ValueError("protected default shadow file mode changed")


def validate_layout(image: Path) -> None:
    if image.stat().st_size != CARD_BYTES:
        raise ValueError(f"image size is not 8 GB fixed geometry: {image.stat().st_size}")
    table = json.loads(run(["sfdisk", "--json", image], capture=True))["partitiontable"]
    if (table.get("label"), table.get("id", "").lower(), table.get("sectorsize"),
            table.get("unit")) != ("dos", "0xc2d0771b", SECTOR, "sectors"):
        raise ValueError(f"unexpected partition-table metadata: {table}")
    expected = [
        (P1_START, P1_SIZE, "c", True),
        (P2_START, P2_SIZE, "83", False),
        (P3_START, P3_SIZE, "7", False),
    ]
    actual = [
        (part.get("start"), part.get("size"), part.get("type", "").lower(),
         bool(part.get("bootable")))
        for part in table.get("partitions", [])
    ]
    if actual != expected:
        raise ValueError(f"partition entries differ from the required 3-partition geometry: {actual}")


def verify_systemd_inventory(rootfs: Path) -> None:
    default = rootfs / "usr/lib/systemd/system/default.target"
    if not default.is_symlink() or os.readlink(default) != "kiddos.target":
        raise ValueError("systemd default target does not give ownership to KiddOS")
    for banned in ("fs-resize.service", "fs-resize.target", "userconfig.service",
                   "usercache.service", "amberelec.target", "amberelec-autostart.service",
                   "emustation.service", "retroarch.service", "webui.service"):
        if not (rootfs / "etc/systemd/system" / banned).is_symlink():
            raise ValueError(f"stock boot component is not masked: {banned}")
    for removed in ("fs-resize.service", "fs-resize.target", "userconfig.service",
                    "usercache.service", "amberelec.target", "amberelec-autostart.service",
                    "emustation.service", "emulationstation.service", "webui.service"):
        path = rootfs / "usr/lib/systemd/system" / removed
        if path.exists() or path.is_symlink():
            raise ValueError(f"stock startup unit remains in the generated SYSTEM: {removed}")
    sysinit_wants = rootfs / "usr/lib/systemd/system/sysinit.target.wants"
    for required in ("kiddos-boot-diagnostics.service", "kiddos-boot-diagnostics.timer",
                    "kiddos-journal-storage.service"):
        if not (sysinit_wants / required).is_symlink():
            raise ValueError(f"early KiddOS service is not enabled: {required}")
    verify_host_provisioned_startup(rootfs)
    verify_deferred_swap(rootfs)
    if (sysinit_wants / "rpp-wireless-consume.service").exists():
        raise ValueError("wireless diagnostic recorder must not gate early initialization")
    target_wants = rootfs / "usr/lib/systemd/system/kiddos.target.wants"
    kiddos_unit_text = (rootfs / "usr/lib/systemd/system/kiddos.target").read_text()
    if "multi-user.target" in kiddos_unit_text or \
            "kiddos-wifi-policy.service" in kiddos_unit_text or \
            "rpp-wireless-health.timer" in kiddos_unit_text:
        raise ValueError("ordinary KiddOS startup still orders network services before Home")
    for unit in ("connman.service", "dbus.service", "iptables.service",
                 "sshd.service", "kiddos-identity.service"):
        if (rootfs / "usr/lib/systemd/system/multi-user.target.wants" / unit).exists():
            raise ValueError(f"network service remains enabled during normal multi-user startup: {unit}")
    for unit in ("kiddos-wifi-policy.service", "rpp-wireless-health.timer"):
        if (target_wants / unit).exists():
            raise ValueError(f"Wi-Fi service is not Parent Center on-demand: {unit}")
    if not (sysinit_wants / "kiddos-runtime-integrity.service").is_symlink():
        raise ValueError("runtime integrity is not started with sysinit.target")
    integrity_text = (rootfs / "usr/lib/systemd/system/kiddos-runtime-integrity.service").read_text()
    if "RequiresMountsFor=/storage" not in integrity_text or \
            "RequiresMountsFor=/storage/roms" in integrity_text or \
            "Before=basic.target" not in integrity_text or \
            "local-fs.target" in integrity_text:
        raise ValueError("runtime integrity is not gated only by STORAGE readiness")
    basic_wants = rootfs / "usr/lib/systemd/system/basic.target.wants"
    if (basic_wants / "kiddos-runtime-integrity.service").exists():
        raise ValueError("runtime integrity still waits for basic.target")
    if (target_wants / "kiddos-runtime-integrity.service").exists():
        raise ValueError("runtime integrity is still deferred until KiddOS target startup")
    if (target_wants / "kiddos-boot-diagnostics.service").exists():
        raise ValueError("early diagnostics must be independent of the KiddOS target")
    if not (target_wants / "rpp-wireless-consume.service").is_symlink():
        raise ValueError("wireless diagnostic recorder is not deferred until KiddOS startup")
    if not (target_wants / "kiddos-offline-network-recovery.service").is_symlink():
        raise ValueError("offline Wi-Fi/SSH recovery is not available without SSH access")
    local_fs_wants = rootfs / "usr/lib/systemd/system/local-fs.target.wants"
    for required in ("storage.mount", "storage-roms.mount"):
        if not (local_fs_wants / required).is_symlink():
            raise ValueError(f"compact-image local-filesystem unit is not enabled: {required}")
    if (target_wants / "storage-roms.mount").exists():
        raise ValueError("GAMES mount remains deferred until the KiddOS target")
    storage_mount = rootfs / "usr/lib/systemd/system/storage.mount"
    storage_mount_text = storage_mount.read_text() if storage_mount.is_file() else ""
    if f"What=/dev/disk/by-uuid/{STORAGE_UUID}" not in storage_mount_text or \
            "Where=/storage" not in storage_mount_text:
        raise ValueError("persistent STORAGE mount is not bound to the KiddOS EXT4 UUID")
    games_mount = rootfs / "usr/lib/systemd/system/storage-roms.mount"
    games_mount_text = games_mount.read_text()
    if "After=storage.mount" not in games_mount_text or \
            "After=local-fs.target" in games_mount_text:
        raise ValueError("GAMES does not start directly after STORAGE becomes ready")
    if (rootfs / "storage/.please_resize_me").exists():
        raise ValueError("stock resize marker exists in SYSTEM")
    if any((rootfs / "usr/lib/systemd/system/multi-user.target.wants" / name).exists()
           for name in ("emustation.service", "retroarch.service", "webui.service",
                        "pulseaudio.service")):
        raise ValueError("stock frontend or redundant audio daemon remains enabled")
    verify_mpv_video_overlay_capabilities(rootfs)


def verify_mpv_video_overlay_capabilities(rootfs: Path) -> None:
    """Check the exact packaged player binary for IPC commands KiddOS uses."""
    player = rootfs / "usr/bin/mpv"
    if not player.is_file():
        raise ValueError("packaged MPV executable is missing")
    binary = player.read_bytes()
    required = (
        b"osd-overlay", b"overlay-add", b"overlay-remove",
        b"video-aspect-override", b"panscan",
    )
    missing = [marker.decode("ascii") for marker in required if marker not in binary]
    if missing:
        raise ValueError(
            "packaged MPV does not expose KiddOS video overlay IPC capability: " +
            ", ".join(missing)
        )


def verify_storage_defaults(storage: Path) -> None:
    required = (
        ".config/kiddos/wifi-enabled.conf", ".config/kiddos/slots.conf",
        ".config/kiddos/experience.conf", ".config/kiddos/audio.conf",
        ".config/kiddos/brightness-limit.conf",
        ".config/kiddos/home-timezone.conf", ".cache/shadow",
        ".cache/ssh", ".cache/kernel-overlays", ".config/rpp-wireless-persist/desired",
        ".config/kiddos/game-progress/states", ".kiddos-diagnostics",
        "roms",
    )
    for relative in required:
        if not (storage / relative).exists():
            raise ValueError(f"mandatory prebuilt STORAGE path is missing: {relative}")
    if (storage / ".config/kiddos/wifi-enabled.conf").read_text() != "wifi-enabled=0\n":
        raise ValueError("factory Wi-Fi configuration is not disabled")
    if (storage / ".config/kiddos/slots.conf").read_text().count('""') != 16:
        raise ValueError("factory slot catalog does not contain sixteen empty slots")
    if (storage / ".config/kiddos/experience.conf").read_text() != \
            "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n":
        raise ValueError("factory experience defaults differ from the product data contract")
    if (storage / ".config/kiddos/home-timezone.conf").read_text() != \
            "America/New_York\n":
        raise ValueError("factory Home timezone is not America/New_York")
    if not (storage / ".config/kiddos/home-timezone.conf").stat().st_mode & stat.S_IRUSR:
        raise ValueError("factory Home timezone is not readable by root")
    retroarch = storage / ".config/retroarch/retroarch.cfg"
    if not retroarch.is_file():
        raise ValueError("factory RetroArch configuration is missing from STORAGE")
    if retroarch_config_value(retroarch, "savestate_directory") != GAME_PROGRESS_STATE_DIR:
        raise ValueError("factory RetroArch savestate_directory differs from the game-progress contract")
    if retroarch_config_value(retroarch, "sort_savestates_enable") not in {"true", "false", "1", "0"}:
        raise ValueError("factory RetroArch sort_savestates_enable is missing or invalid")
    if retroarch_config_value(retroarch, "video_font_enable") != "false":
        raise ValueError("factory RetroArch notifications are not disabled")
    if retroarch_config_value(retroarch, "video_shader_enable") != "true":
        raise ValueError("factory RetroArch shaders are not enabled")
    if retroarch_config_value(
            storage / ".config/retroarch/retroarch-core-options.cfg",
            "gambatte_gb_colorization") != "GBC":
        raise ValueError("factory Gambatte compatibility colorization is not enabled")
    validate_effective_gb_presentation(storage)
    if not (storage / ".config/kiddos/game-progress/states").is_dir():
        raise ValueError("factory game-progress save-state directory is missing")
    if (storage / ".config/rpp-wireless-persist/desired").read_text() != "aircrack\n":
        raise ValueError("wireless driver selection was not preprovisioned")
    if (storage / ".please_resize_me").exists() or (storage / ".configured").exists():
        raise ValueError("STORAGE contains stock first-boot resize/configuration markers")
    if any((storage / ".cache/ssh").iterdir()):
        raise ValueError("STORAGE includes a pre-generated device SSH key")
    for root in (storage / ".cache/connman", storage / ".config/connman"):
        if root.is_dir() and any(root.iterdir()):
            raise ValueError(f"STORAGE includes a cloned ConnMan profile: {root}")
    if not (storage / ".config/kiddos/wifi-enabled.conf").stat().st_mode & stat.S_IRUSR:
        raise ValueError("factory Wi-Fi preference is not readable by root")


def verify_runtime_inventory(rootfs: Path, inventory: dict[str, object]) -> None:
    if inventory.get("version") != 2:
        raise ValueError("SYSTEM runtime inventory has an unsupported version")
    records = {entry["path"]: entry for entry in inventory["files"]}
    if len(records) != len(inventory["files"]):
        raise ValueError("SYSTEM runtime inventory contains duplicate logical paths")
    for entry in inventory["files"]:
        system_path = entry.get("system_path")
        if not isinstance(system_path, str) or system_path.startswith("/") or ".." in Path(system_path).parts:
            raise ValueError(f"unsafe direct SYSTEM runtime path: {system_path}")
        path = rootfs / system_path
        if (path.is_symlink() or not path.is_file() or
                sha256(path) != entry.get("sha256") or
                path.stat().st_size != entry.get("size") or
                stat.S_IMODE(path.stat().st_mode) != entry.get("mode")):
            raise ValueError(f"SYSTEM runtime inventory does not match {system_path}")
    for relative, expected in ((".kiddos/kiddos-ui", EXPECTED["ui"]),
                               (".kiddos/retropixel-server", EXPECTED["hardware"]),
                               (".kiddos/libkiddos-system-overlay.so",
                                EXPECTED["game_overlay"])):
        entry = records.get(relative)
        if not entry or entry["sha256"] != expected:
            raise ValueError(f"accepted SYSTEM executable hash mismatch: {relative}")


def validate_assembled_storage(image: Path, build: Path) -> None:
    storage_final = build / "STORAGE.final.ext4"
    extract_partition(image, storage_final, P2_START, P2_SIZE)
    run(["e2fsck", "-fn", storage_final])
    verify_ext4_features(storage_final)
    values = dict(
        line.split("=", 1) for line in run(
            ["blkid", "-p", "-o", "export", storage_final], capture=True
        ).splitlines() if "=" in line
    )
    if (values.get("TYPE"), values.get("LABEL"), values.get("UUID")) != \
            ("ext4", STORAGE_LABEL, STORAGE_UUID):
        raise ValueError(f"assembled STORAGE metadata mismatch: {values}")
    checks = {
        "/.config/kiddos/wifi-enabled.conf": "wifi-enabled=0\n",
        "/.config/kiddos/slots.conf": "KIDDOS_SLOTS_V1\n" + '""\n' * 16,
        "/.config/kiddos/experience.conf":
            "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n",
        "/.config/kiddos/home-timezone.conf": "America/New_York\n",
        "/.config/rpp-wireless-persist/desired": "aircrack\n",
    }
    for path, expected in checks.items():
        actual, error, status = debugfs_read(storage_final, f"cat {path}")
        if status != 0:
            raise ValueError(f"debugfs could not read assembled STORAGE path: {path}: {error.strip()}")
        if actual != expected:
            raise ValueError(f"assembled STORAGE configuration differs: {path}")
    retroarch_config, config_error, config_status = debugfs_read(
        storage_final, "cat /.config/retroarch/retroarch.cfg"
    )
    if config_status != 0:
        raise ValueError(
            "debugfs could not read assembled RetroArch configuration: "
            + config_error.strip()
        )
    if retroarch_config_value_text(
            retroarch_config, "savestate_directory", "assembled RetroArch configuration") \
            != GAME_PROGRESS_STATE_DIR:
        raise ValueError("assembled RetroArch save-state path differs from the game-progress contract")
    if retroarch_config_value_text(
            retroarch_config, "sort_savestates_enable", "assembled RetroArch configuration") \
            not in {"true", "false", "1", "0"}:
        raise ValueError("assembled RetroArch sort_savestates_enable is missing or invalid")
    for key, value in (("video_font_enable", "false"),
                       ("video_shader_enable", "true")):
        if retroarch_config_value_text(
                retroarch_config, key, "assembled RetroArch configuration") != value:
            raise ValueError(f"assembled RetroArch {key} differs from Kid Mode")
    core_options, core_error, core_status = debugfs_read(
        storage_final, "cat /.config/retroarch/retroarch-core-options.cfg"
    )
    if core_status != 0:
        raise ValueError(
            "debugfs could not read assembled RetroArch core options: "
            + core_error.strip()
        )
    if retroarch_config_value_text(
            core_options, "gambatte_gb_colorization",
            "assembled RetroArch core options") != "GBC":
        raise ValueError("assembled Gambatte colorization is not GBC compatibility mode")
    gambatte_override, override_error, override_status = debugfs_read(
        storage_final,
        "cat /.config/retroarch/config/Gambatte/Gambatte.opt",
    )
    if override_status != 0:
        raise ValueError(
            "debugfs could not read assembled Gambatte core override: "
            + override_error.strip()
        )
    if retroarch_config_value_text(
            gambatte_override, "gambatte_gb_colorization",
            "assembled Gambatte core override") != "GBC":
        raise ValueError("assembled Gambatte core override is not GBC compatibility mode")
    for directory in ("/.config/kiddos/game-progress",
                      "/.config/kiddos/game-progress/states"):
        details, error, status = debugfs_read(storage_final, f"stat {directory}")
        if status != 0 or "Type: directory" not in details:
            raise ValueError(
                f"assembled game-progress directory is missing: {directory}: {error.strip()}"
            )
    font, _, _ = debugfs_read(
        storage_final,
        "stat /.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf",
    )
    if "Size: 240312" not in font or not debugfs_root_owned(font):
        raise ValueError("assembled STORAGE mandatory font is missing or has invalid ownership")
    ssh, _, _ = debugfs_read(storage_final, "ls -p /.cache/ssh")
    if any(name in ssh for name in ("ssh_host_rsa_key", "ssh_host_ecdsa_key", "ssh_host_ed25519_key")):
        raise ValueError("assembled STORAGE contains cloned SSH host keys")
    for path in ("/.configured", "/.cache/systemd-machine-id",
                 "/.config/kiddos/hostname"):
        output, error, _ = debugfs_read(storage_final, f"stat {path}")
        if "File not found" not in (output + error):
            raise ValueError(f"assembled STORAGE contains first-boot or device identity state: {path}")
    resize_marker, marker_error, marker_status = debugfs_read(
        storage_final, "stat /.please_resize_me"
    )
    if "File not found" not in (resize_marker + marker_error):
        raise ValueError("fixed-geometry STORAGE must not include /.please_resize_me")
    for path in ("/.cache/connman", "/.config/connman"):
        output, error, _ = debugfs_read(storage_final, f"ls -p {path}")
        if any(profile in (output + error) for profile in ("wifi_", "wifi-")):
            raise ValueError(f"assembled STORAGE contains a cloned network profile: {path}")
    diagnostics, _, _ = debugfs_read(storage_final, "stat /.kiddos-diagnostics")
    if "Mode:  0700" not in diagnostics or not debugfs_root_owned(diagnostics):
        raise ValueError("assembled STORAGE diagnostics directory has unsafe ownership or permissions")


def validate_assembled_diagnostics(system_root: Path, storage_final: Path) -> list[str]:
    units = system_root / "usr/lib/systemd/system"
    sysinit = units / "sysinit.target.wants"
    target = units / "kiddos.target.wants"
    service = units / "kiddos-boot-diagnostics.service"
    timer = units / "kiddos-boot-diagnostics.timer"
    snapshot = units / "kiddos-boot-diagnostics-snapshot.service"
    journal = units / "kiddos-journal-storage.service"
    code = system_root / "usr/libexec/kiddos-boot-diagnostics"
    if not code.is_file() or not code.stat().st_mode & stat.S_IXUSR:
        raise ValueError("assembled SYSTEM lacks executable KiddOS boot diagnostics")
    if code.read_bytes() != (SCRIPT_DIR / "system/kiddos-boot-diagnostics.py").read_bytes():
        raise ValueError("assembled SYSTEM diagnostic implementation differs from its source")
    if not (sysinit / service.name).is_symlink() or not (sysinit / timer.name).is_symlink():
        raise ValueError("assembled SYSTEM does not enable independent early diagnostics and snapshots")
    if (target / service.name).exists() or (target / timer.name).exists():
        raise ValueError("assembled KiddOS target incorrectly gates boot diagnostic collection")
    service_text = service.read_text(encoding="utf-8")
    snapshot_text = snapshot.read_text(encoding="utf-8")
    timer_text = timer.read_text(encoding="utf-8")
    journal_text = journal.read_text(encoding="utf-8")
    if "Type=exec" not in service_text or "Before=basic.target" not in service_text or \
            "Requires=" in service_text or "RequiresMountsFor" in service_text:
        raise ValueError("assembled early diagnostics are not independent and best effort")
    if "Requires=" in snapshot_text or "OnBootSec=60s" not in timer_text or \
            "OnUnitActiveSec=60s" not in timer_text:
        raise ValueError("assembled periodic snapshots are gated or not bounded")
    if "After=var.mount local-fs.target storage.mount" not in journal_text or \
            "Before=systemd-journal-flush.service" not in journal_text or \
            "RequiresMountsFor" in journal_text:
        raise ValueError("assembled journal setup lacks direct optional STORAGE ordering or gates boot")
    if not (sysinit / journal.name).is_symlink():
        raise ValueError("assembled persistent journal setup is not enabled")
    verify_host_provisioned_startup(system_root)
    verify_deferred_swap(system_root)
    journal_config = system_root / "etc/systemd/journald.conf.d/kiddos-storage.conf"
    config_text = journal_config.read_text(encoding="ascii")
    if "SystemMaxUse=16M" not in config_text or "RuntimeMaxUse=8M" not in config_text:
        raise ValueError("assembled journal retention is not bounded")
    expected_state = {
        "failed units and jobs": "--failed",
        "pending startup jobs": "list-jobs",
        "mount status": "describe_mount(",
        "hardware readiness": "power_supply",
        "network and audio readiness": "asound-cards",
        "recent journal records": "journalctl",
        "KiddOS output and exit status": "process-output=",
        "credential filtering": "[REDACTED]",
    }
    for label, content in expected_state.items():
        if content not in code.read_text(encoding="utf-8"):
            raise ValueError(f"assembled diagnostic code lacks {label}")
    storage_meta, _, _ = debugfs_read(storage_final, "stat /.kiddos-diagnostics")
    if "Mode:  0700" not in storage_meta or not debugfs_root_owned(storage_meta):
        raise ValueError("assembled diagnostic destination is not private and root-owned")
    return [
        "PASS: early sysinit diagnostic and snapshot units exist in assembled SYSTEM and do not require KiddOS Home or STORAGE.",
        "PASS: deferred snapshots include the kernel ring buffer, available initramfs log, early systemd journal, failures, jobs, mount status, hardware readiness, and KiddOS exit state.",
        "PASS: diagnostic and journal retention are bounded; diagnostic text is credential-filtered, with durable snapshot writes and lightweight event appends.",
        "PASS: if systemd starts without STORAGE, best-effort diagnostics persist to RETROPIXEL FAT independently of KiddOS Home.",
        "LIMIT: the stock initramfs is byte-for-byte retained and has no persistent FAT fallback. If boot stops before systemd diagnostics start, only visible output and volatile kernel messages remain.",
        "PASS: offline retrieval script reads the systemd-time FAT fallback and uses read-only debugfs for STORAGE; no mount or repair is required.",
    ]


def build_runtime_inventory_test(rootfs: Path, scratch: Path) -> None:
    manifest = rootfs / "usr/share/kiddos-release/runtime/runtime-inventory.json"
    document = json.loads(manifest.read_text(encoding="utf-8"))
    system = scratch / "runtime-system"
    for entry in document.get("files", []):
        source = rootfs / entry["system_path"]
        target = system / entry["system_path"]
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        target.chmod(entry["mode"])
    env = os.environ.copy()
    env.update({
        "KIDDOS_RUNTIME_SYSTEM_ROOT": str(system),
        "KIDDOS_RUNTIME_MANIFEST": str(manifest),
        "KIDDOS_BOOT_DIAGNOSTICS": "/bin/true",
        "KIDDOS_RUNTIME_ENV_FILE": str(scratch / "runtime-overrides.env"),
        "KIDDOS_RUNTIME_UPDATE_ROOT": str(scratch / "authorized-updates"),
        "KIDDOS_RUNTIME_UPDATE_MANIFEST": str(
            scratch / "storage/.config/kiddos/runtime-overrides.json"
        ),
    })
    features = run(
        ["python3", SCRIPT_DIR / "system/kiddos-runtime-integrity.py", "--features"],
        env=env, capture=True,
    ).strip()
    if features != "authorized-runtime-updates-v1":
        raise ValueError("packaged runtime verifier lacks persistent update support")
    run(["python3", SCRIPT_DIR / "system/kiddos-runtime-integrity.py"], env=env)
    update_manifest = Path(env["KIDDOS_RUNTIME_UPDATE_MANIFEST"])
    update_manifest.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    update_manifest.parent.chmod(0o700)
    update_payload = b"authorized-pass10-ui"
    update_target = (Path(env["KIDDOS_RUNTIME_UPDATE_ROOT"]) /
                     "pass10-test/.kiddos/kiddos-ui")
    update_target.parent.mkdir(parents=True, exist_ok=True)
    update_target.write_bytes(update_payload)
    update_target.chmod(0o755)
    update_manifest.write_text(json.dumps({
        "version": 1,
        "generation": "pass10-test",
        "files": [{
            "path": ".kiddos/kiddos-ui",
            "sha256": hashlib.sha256(update_payload).hexdigest(),
            "size": len(update_payload),
            "mode": 0o755,
        }],
    }), encoding="ascii")
    update_manifest.chmod(0o600)
    run(["python3", SCRIPT_DIR / "system/kiddos-runtime-integrity.py"], env=env)
    runtime_env_file = Path(env["KIDDOS_RUNTIME_ENV_FILE"])
    if str(update_target) not in runtime_env_file.read_text(encoding="ascii"):
        raise ValueError("authorized SYSTEM UI override was not selected")
    update_target.write_bytes(b"tampered-pass10-ui")
    run(["python3", SCRIPT_DIR / "system/kiddos-runtime-integrity.py"], env=env)
    if runtime_env_file.exists():
        raise ValueError("corrupt authorized UI override did not fall back to SYSTEM")

    entries = json.loads(manifest.read_text(encoding="utf-8"))["files"]
    victim = system / entries[0]["system_path"]
    victim.write_bytes(b"corrupted runtime test")
    result = subprocess.run(
        ["python3", SCRIPT_DIR / "system/kiddos-runtime-integrity.py"],
        env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
    )
    if result.returncode == 0 or "failed integrity validation" not in result.stderr:
        raise ValueError("corrupted immutable SYSTEM runtime file was not detected")
    if sha256(victim) == entries[0]["sha256"]:
        raise ValueError("corrupt SYSTEM runtime file unexpectedly changed during validation")
    run(["python3", SCRIPT_DIR / "tests/runtime-integrity-updates-test.py"],
        env=env)


def write_manifest(out: Path, image: Path, compressed: Path,
                   games_template: Path,
                   hashes: dict[str, str], inventory: dict[str, object],
                   scratch: Path, source_commit: str | None = None,
                   validation_commit: str | None = None,
                   development_intermediate: bool = False,
                   logo_profile: str = "both",
                   source_tree_hash: str | None = None,
                   source_snapshot_hash: str | None = None) -> None:
    current_commit = run(["git", "-C", ROOT, "rev-parse", "HEAD"], capture=True).strip()
    source_commit = source_commit or current_commit
    validation_commit = validation_commit or current_commit
    branch = run(["git", "-C", ROOT, "branch", "--show-current"], capture=True).strip()
    input_hashes = {
        "stock": sha256(STOCK), "dtb": sha256(DTB), "aircrack": sha256(AIRCRACK),
        "ui": sha256(UI), "hardware": sha256(HARDWARE),
        "game_control_overlay": sha256(GAME_OVERLAY),
        "boot_logo_source": sha256(ROOT / "firmware/branding/kiddos-boot-logo.png"),
        "boot_logo_png": sha256(out / "branding/kiddos-boot-logo-720.png"),
        "boot_logo_bmp": sha256(out / "branding/kiddos-boot-logo-720.bmp"),
    }
    lines = [
        ("product=KiddOS Green development 2026-12-13"
         if development_intermediate else "product=KiddOS compact expandable release"),
        f"image_variant={'compact-expandable-development' if development_intermediate else 'compact-expandable-release'}",
        f"branch={branch}",
        f"commit={source_commit}",
        f"product_main_commit={DEVELOPMENT_BASE_COMMIT}",
        f"validation_commit={validation_commit}",
        f"image={image.name}",
        f"image_bytes={image.stat().st_size}",
        f"image_sha256={hashes['image']}",
        f"compressed_image={compressed.name}",
        f"compressed_bytes={compressed.stat().st_size}",
        f"compressed_sha256={hashes['compressed']}",
        f"games_template={games_template.name}",
        f"games_template_bytes={games_template.stat().st_size}",
        f"games_template_sha256={hashes['games_template']}",
        f"storage_partition_sha256={hashes['storage']}",
        f"system_squashfs_sha256={hashes['system']}",
        "games_template_entertainment_content=included:false",
        f"raw_image_bytes={CARD_BYTES}",
        f"minimum_supported_card_bytes={MIN_CARD_BYTES}",
        f"minimum_supported_games_sectors={MIN_GAMES_SECTORS}",
        "partition_table=dos-mbr",
        f"disk_identifier=0x{DISK_ID:08x}",
        f"partition1_start={P1_START}",
        f"partition1_sectors={P1_SIZE}",
        f"partition1_fat_uuid={BOOT_UUID}",
        f"partition2_start={P2_START}",
        f"partition2_initial_sectors={P2_SIZE}",
        f"partition2_fixed_sectors={P2_SIZE}",
        f"partition2_ext4_uuid={STORAGE_UUID}",
        f"partition3_start={P3_START}",
        f"partition3_sectors={P3_SIZE}",
        f"games_template_exfat_guid={GAMES_GUID}",
        "host_games_formatter=mkfs.exfat-label-GAMES-128KiB-clusters",
        f"kernel_sha256={hashes['kernel']}",
        f"linux_dtb_sha256={hashes['dtb']}",
        f"boot_dtb_sha256={hashes['boot_dtb']}",
        f"aircrack_module_sha256={hashes['aircrack']}",
        f"accepted_ui_sha256={hashes['ui']}",
        f"device_source_tree={'working-tree-snapshot' if development_intermediate else EXPECTED_DEVICE_TREE}",
        f"accepted_hardware_sha256={hashes['hardware']}",
        f"runtime_inventory_files={len(inventory['files'])}",
        "factory_wifi=disabled",
        "stock_resize_unit=masked",
        "kiddos_firstboot_resize_marker=included:false",
        "kiddos_firstboot_expansion=included:false",
        "games_partition=created-in-image-expanded-on-host",
        "games_template=content-free-validation-template-not-flash-source",
        "stock_userconfig_service=masked",
        "stock_frontend_startup=removed",
        "aircrack_first_boot_selection=preprovisioned-no-bootstrap-reboot",
        "device_identity=generated-on-device-machine-id-host-keys-and-hostname",
        "personal_media_or_network_credentials=included:false",
        "boot_logo=generated-720x720-rgb-png-and-24bit-bmp3",
        "bootloader_and_kernel_rebuilt=false",
        "kernel=byte-for-byte-pinned-stock",
        "initramfs_modified=false",
        f"boot_logo_profile={logo_profile}",
        f"initramfs_splash={'overridden-with-native-kiddos-logo' if LOGO_PROFILES[logo_profile]['initramfs'] else 'disabled-with-nosplash-boot-argument'}",
        "shutdown_logo=720x720-kiddos-framebuffer-write-after-home-stop",
        "pre_systemd_fat_diagnostics=unavailable-stock-initramfs-unchanged",
        "diagnostics=systemd-persistent-storage-with-boot-fat-fallback",
        "storage_ext4_features=stock-checker-compatible-no-orphan_file",
        "filesystem_checks=FAT32-ext4-exFAT-SquashFS-passed",
        "host_provisioned_startup=verified-no-resize-service-or-gates",
        "content_free=verified",
        "image_geometry=validated",
        "systemd_dependencies=verified-no-cycles",
        "device_bootability=not-tested",
        "physical_acceptance=pending-owner",
    ]
    if development_intermediate:
        lines.extend((
            "private_development_media_in_image=included:false",
            "development_content_seed=separate-private-provisioning-package",
            "source_snapshot=source-snapshot.tar.gz",
            f"source_snapshot_sha256={source_snapshot_hash}",
            f"working_tree_source_sha256={source_tree_hash}",
        ))
    lines.extend(f"input_{name}_sha256={digest}" for name, digest in input_hashes.items())
    (out / "manifest.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    build_manifest = {
        "schema_version": 1,
        "product": "KiddOS Green content-free development image",
        "product_main_commit": DEVELOPMENT_BASE_COMMIT,
        "factory_builder": {"branch": branch, "commit": source_commit},
        "validation_commit": validation_commit,
        "artifacts": {
            "raw_image": {"name": image.name, "bytes": image.stat().st_size,
                          "sha256": hashes["image"]},
            "compressed_image": {"name": compressed.name,
                                  "bytes": compressed.stat().st_size,
                                  "sha256": hashes["compressed"]},
            "games_template": {"name": games_template.name,
                               "bytes": games_template.stat().st_size,
                               "sha256": hashes["games_template"],
                               "exfat_volume_guid": GAMES_GUID,
                               "purpose": "content-free filesystem validation template; not a card image"},
            "source_snapshot": {"name": "source-snapshot.tar.gz",
                                "sha256": source_snapshot_hash}
            if development_intermediate else None,
        },
        "inputs_sha256": input_hashes,
        "boot_logo_profile": logo_profile,
        "partition_contract": {
            "table": "DOS/MBR",
            "image_partitions": [
                {"name": "RETROPIXEL", "type": "0x0c", "start_sector": P1_START,
                 "sectors": P1_SIZE, "filesystem": "FAT32", "uuid": BOOT_UUID},
                {"name": "STORAGE", "type": "0x83", "start_sector": P2_START,
                 "sectors": P2_SIZE, "filesystem": "ext4", "uuid": STORAGE_UUID},
                {"name": "GAMES", "type": "0x07", "start_sector": P3_START,
                 "sectors": P3_SIZE, "filesystem": "exFAT", "label": GAMES_LABEL},
            ],
            "host_provisioning": {
                "storage_sectors": EXPANDED_P2_SIZE,
                "games_start_sector": P3_START,
                "games_sectors": "actual-card-sectors-minus-games-start",
                "games_filesystem": "exFAT",
                "games_label": GAMES_LABEL,
                "games_formatter": "host mkfs.exfat, 128 KiB clusters",
                "games_volume_serial": "generated by stock formatter; runtime mounts by label",
                "minimum_card_bytes": MIN_CARD_BYTES,
                "maximum_card_sectors": 0xFFFFFFFF,
                "device_resizing": False,
            },
        },
        "content_free": True,
        "physical_flash_performed": False,
        "hardware_boot_tested": False,
    }
    (out / "BUILD-MANIFEST.json").write_text(
        json.dumps(build_manifest, sort_keys=True, indent=2) + "\n",
        encoding="utf-8",
    )


def source_snapshot_entries() -> list[Path]:
    roots = (ROOT / "device", ROOT / "firmware/branding",
             ROOT / "tools/release-image")
    entries: list[Path] = []
    ignored_directories = {".git", "__pycache__", "build"}
    for root in roots:
        if not root.is_dir() or root.is_symlink():
            raise ValueError(f"source snapshot root is missing or unsafe: {root}")
        entries.append(root)
        for current, directories, filenames in os.walk(root, followlinks=False):
            current_path = Path(current)
            directories[:] = sorted(
                name for name in directories if name not in ignored_directories
            )
            for name in sorted(directories):
                entries.append(current_path / name)
            for name in sorted(filenames):
                if name.endswith((".pyc", ".pyo")):
                    continue
                entries.append(current_path / name)
    return sorted(set(entries), key=lambda path: path.relative_to(ROOT).as_posix())


def source_tree_digest(entries: list[Path] | None = None) -> str:
    digest = hashlib.sha256()
    for path in entries or source_snapshot_entries():
        relative = path.relative_to(ROOT).as_posix()
        info = path.lstat()
        digest.update(relative.encode("utf-8") + b"\0")
        digest.update(f"{stat.S_IMODE(info.st_mode):04o}\0".encode("ascii"))
        if stat.S_ISLNK(info.st_mode):
            digest.update(b"link\0" + os.readlink(path).encode("utf-8"))
        elif stat.S_ISREG(info.st_mode):
            digest.update(b"file\0")
            with path.open("rb") as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(block)
        elif stat.S_ISDIR(info.st_mode):
            digest.update(b"directory\0")
        else:
            raise ValueError(f"unsupported source snapshot file type: {path}")
        digest.update(b"\0")
    return digest.hexdigest()


def write_source_snapshot(output: Path) -> tuple[str, str]:
    entries = source_snapshot_entries()
    tree_hash = source_tree_digest(entries)
    snapshot = output / "source-snapshot.tar.gz"
    with snapshot.open("wb") as raw:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw,
                           mtime=SOURCE_DATE_EPOCH) as compressed:
            with tarfile.open(fileobj=compressed, mode="w") as archive:
                for path in entries:
                    relative = path.relative_to(ROOT).as_posix()
                    info = archive.gettarinfo(str(path), arcname=relative)
                    info.uid = 0
                    info.gid = 0
                    info.uname = ""
                    info.gname = ""
                    info.mtime = SOURCE_DATE_EPOCH
                    if info.isfile():
                        with path.open("rb") as stream:
                            archive.addfile(info, stream)
                    else:
                        archive.addfile(info)
    return tree_hash, sha256(snapshot)


def build(output_arg: Path, *, development_intermediate: bool = False,
          logo_profile: str = "both") -> None:
    if logo_profile not in LOGO_PROFILES:
        raise ValueError(f"unknown boot logo profile: {logo_profile}")
    profile = LOGO_PROFILES[logo_profile]
    geometry_check()
    require_tools()
    validate_inputs(development_intermediate=development_intermediate)
    output_arg = output_arg.resolve()
    if output_arg.exists() or output_arg.is_symlink():
        raise ValueError(f"refusing to reuse output directory: {output_arg}")
    output_arg.parent.mkdir(parents=True, exist_ok=True)
    WORKSPACE.mkdir(parents=True, exist_ok=True)
    SCRATCH_ROOT.mkdir(parents=True, exist_ok=True)

    safety = SCRIPT_DIR / "build-safety.py"
    run([
        "python3", safety, "preflight",
        "--path", WORKSPACE, "--path", output_arg.parent, "--path", SCRATCH_ROOT,
        "--minimum-free-gib", "20", "--minimum-memory-gib", "6",
    ])
    git_common = Path(run([
        "git", "-C", ROOT, "rev-parse", "--path-format=absolute", "--git-common-dir",
    ], capture=True).strip())
    lock_path = git_common / "kiddos-release-image-builder.lock"
    with lock_path.open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as error:
            raise ValueError("another KiddOS release image build is active") from error

        run(["python3", safety, "recover", "--root", SCRATCH_ROOT, "--keep", "3"])
        run_id = f"run-owned-boot-{time.strftime('%Y%m%dT%H%M%SZ', time.gmtime())}-{os.getpid()}"
        scratch = Path(run([
            "python3", safety, "create", "--root", SCRATCH_ROOT,
            "--run-id", run_id,
        ], capture=True).strip())
        out = output_arg
        out.mkdir()
        log_path = out / "build.log"
        with log_path.open("w", encoding="utf-8") as log:
            saved_stdout, saved_stderr = os.dup(1), os.dup(2)
            os.dup2(log.fileno(), 1)
            os.dup2(log.fileno(), 2)
            try:
                try:
                    print(f"Branch: {run(['git', '-C', ROOT, 'branch', '--show-current'], capture=True).strip()}")
                    print(f"Source commit: {run(['git', '-C', ROOT, 'rev-parse', 'HEAD'], capture=True).strip()}")
                    print(f"Scratch workspace: {scratch}")
                    print(f"Stock image: {STOCK} ({sha256(STOCK)})")
                    build_dir = scratch / "work"
                    build_dir.mkdir(parents=True, exist_ok=True)
                    rootfs = build_dir / "rootfs"
                    storage_tree = build_dir / "storage"
                    games_tree = build_dir / "games"
                    stock_system = build_dir / "SYSTEM.stock.squashfs"
                    stock_kernel = build_dir / "KERNEL.stock"
                    kernel = build_dir / "KERNEL.kiddos"
                    image = out / (
                        INTERMEDIATE_DEVELOPMENT_IMAGE_NAME
                        if development_intermediate else CHRISTMAS_RELEASE_IMAGE_NAME
                    )
                    compressed_image = Path(str(image) + ".gz")
                    games_template = out / "GAMES.template.exfat"
                    branding = out / "branding"
                    branding.mkdir()
                    run(["bash", SCRIPT_DIR / "prepare-branding.sh", branding])
                    mtools_config = build_dir / "mtools.conf"
                    mtools_run(["mcopy", "a:SYSTEM", stock_system], mtools_config,
                               {"a": (STOCK, SYSTEM_OFFSET)})
                    mtools_run(["mcopy", "a:KERNEL", stock_kernel], mtools_config,
                               {"a": (STOCK, SYSTEM_OFFSET)})
                    require_hash(stock_kernel, "kernel")
                    if stock_system.stat().st_size < 512 * 1024 * 1024:
                        raise ValueError("pinned stock SYSTEM is unexpectedly small")
                    run(["unsquashfs", "-s", stock_system])
                    run([
                        "/usr/bin/time", "-v", "-o", out / "unsquashfs-stock.time",
                        "unsquashfs", "-mem", "1G", "-processors", "2",
                        "-no-progress", "-d", rootfs, stock_system,
                    ])
                    storage_tree.mkdir()
                    games_tree.mkdir()
                    copy_defaults(rootfs, storage_tree)
                    patch_retroarch(rootfs)
                    patch_storage_progress_config(storage_tree)
                    create_games_tree(rootfs, storage_tree, games_tree, branding)
                    create_wireless_state(storage_tree, AIRCRACK)
                    verify_storage_defaults(storage_tree)
                    shutil.copyfile(stock_kernel, kernel)
                    require_hash(kernel, "kernel")
                    root_inventory = prepare_rootfs(rootfs, storage_tree, games_tree, branding)
                    inventory = root_inventory
                    verify_runtime_inventory(rootfs, root_inventory)
                    verify_storage_defaults(storage_tree)
                    verify_systemd_inventory(rootfs)
                    validate_units(rootfs)
                    build_runtime_inventory_test(rootfs, build_dir)
                    run(["python3", SCRIPT_DIR / "tests/runtime-payload-coherence-test.py"])
                    run(["python3", SCRIPT_DIR / "tests/deferred-swap-order-test.py"])
                    run(["python3", SCRIPT_DIR / "tests/factory_audit_test.py"])

                    system = build_dir / "SYSTEM.kiddos.squashfs"
                    run([
                        "mksquashfs", rootfs, system, "-noappend", "-all-root",
                        "-no-xattrs", "-comp", "lzo", "-Xalgorithm", "lzo1x_999",
                        "-Xcompression-level", "9", "-b", "524288", "-no-tailends",
                        "-processors", "2", "-mem", "2G", "-repro-time",
                        str(SOURCE_DATE_EPOCH),
                    ])
                    run(["unsquashfs", "-s", system])
                    if system.stat().st_size >= P1_SIZE * SECTOR - SYSTEM_OFFSET - 32 * 1024 * 1024:
                        raise ValueError("new SYSTEM does not leave a safe FAT32 free-space margin")

                    storage_raw, games_raw = prepare_filesystems(
                        rootfs, storage_tree, games_tree, build_dir
                    )
                    run(["python3", SCRIPT_DIR / "factory-audit.py", "storage", storage_raw])
                    storage_uuid, games_uuid = verify_filesystem_metadata(storage_raw, games_raw)
                    verify_ext4_ownership(storage_raw)
                    out.mkdir(parents=True, exist_ok=True)
                    self_test_units = out / "systemd-verify.txt"
                    self_test_units.write_text(
                        "systemd-analyze verify completed successfully against the production SYSTEM tree.\n",
                        encoding="utf-8",
                    )

                    with image.open("wb") as stream:
                        stream.truncate(CARD_BYTES)
                    run([
                        "dd", f"if={STOCK}", f"of={image}", "bs=512",
                        f"count={P2_START}", "conv=sparse,notrunc", "status=none",
                    ])
                    make_mbr(image)
                    copy_partition(image, storage_raw, P2_START)
                    copy_partition(image, games_raw, P3_START)

                    # Replace only release-owned files on the retained boot FAT.
                    for name in ("SYSTEM", "SYSTEM.MD5", "KERNEL", "KERNEL.MD5",
                                 "logo.bmp", DTB_NAME):
                        mtools_run(["mdel", f"a:{name}"], mtools_config,
                                   {"a": (image, SYSTEM_OFFSET)})
                    system_md5 = build_dir / "SYSTEM.MD5"
                    system_md5.write_text(
                        hashlib.md5(system.read_bytes()).hexdigest() + "  target/SYSTEM\n",
                        encoding="ascii",
                    )
                    kernel_md5 = build_dir / "KERNEL.MD5"
                    kernel_md5.write_text(
                        hashlib.md5(kernel.read_bytes()).hexdigest() + "  target/KERNEL\n",
                        encoding="ascii",
                    )
                    accepted_dtb = build_dir / DTB_NAME
                    derive_dtb(DTB, accepted_dtb, build_dir, logo_profile)
                    staged = [system, system_md5, kernel, kernel_md5, accepted_dtb]
                    if profile["uboot"] or profile["kernel"]:
                        staged.append(branding / "kiddos-boot-logo-720.bmp")
                    if profile["initramfs"]:
                        staged.append(SCRIPT_DIR / "post-sysroot.sh")
                    for path in staged:
                        os.utime(path, (SOURCE_DATE_EPOCH, SOURCE_DATE_EPOCH))
                    boot_files = [
                        (system, "a:SYSTEM"), (system_md5, "a:SYSTEM.MD5"),
                        (kernel, "a:KERNEL"), (kernel_md5, "a:KERNEL.md5"),
                        (accepted_dtb, f"a:{DTB_NAME}"),
                    ]
                    if profile["uboot"]:
                        boot_files.append((branding / "kiddos-boot-logo-720.bmp", "a:logo.bmp"))
                    if profile["kernel"]:
                        boot_files.append((branding / "kiddos-boot-logo-720.bmp", "a:logo_kernel.bmp"))
                    if profile["initramfs"]:
                        boot_files.append((SCRIPT_DIR / "post-sysroot.sh", "a:post-sysroot.sh"))
                    for source, target in boot_files:
                        mtools_run(["mcopy", "-o", source, target], mtools_config,
                                   {"a": (image, SYSTEM_OFFSET)})
                    selected_config = f"extlinux/{DTB_NAME}.conf"
                    config_source = build_dir / "selected-boot-config.stock"
                    config_target = build_dir / "selected-boot-config.splash"
                    mtools_run(["mcopy", f"a:{selected_config}", config_source],
                               mtools_config, {"a": (image, SYSTEM_OFFSET)})
                    config_target.write_bytes(with_loglevel(
                        config_source.read_bytes(), nosplash=not profile["initramfs"]))
                    mtools_run(["mcopy", "-o", config_target, f"a:{selected_config}"],
                               mtools_config, {"a": (image, SYSTEM_OFFSET)})
                    run([
                        "python3", SCRIPT_DIR / "normalize-fat-timestamps.py", image,
                        str(SOURCE_DATE_EPOCH), str(SYSTEM_OFFSET), str(P1_SIZE * SECTOR),
                    ])
                    validate_layout(image)
                    if hash_region(image, P3_START * SECTOR, P3_SIZE * SECTOR) != sha256(games_raw):
                        raise ValueError("final GAMES partition differs from its verified exFAT image")

                    boot_raw = build_dir / "RETROPIXEL.final.fat"
                    extract_partition(image, boot_raw, P1_START, P1_SIZE)
                    run(["fsck.vfat", "-n", "-v", boot_raw])
                    boot_values = dict(
                        line.split("=", 1) for line in run(
                            ["blkid", "-p", "-o", "export", boot_raw], capture=True
                        ).splitlines() if "=" in line
                    )
                    if (boot_values.get("TYPE"), boot_values.get("LABEL"), boot_values.get("UUID")) != \
                            ("vfat", BOOT_LABEL, BOOT_UUID):
                        raise ValueError(f"boot FAT UUID/type/label mismatch: {boot_values}")
                    if sha256(boot_raw) != sha256(build_dir / "RETROPIXEL.final.fat"):
                        raise ValueError("final boot FAT read-back checksum changed")
                    boot_hashes = check_boot_config(
                        image, STOCK, build_dir, mtools_config, branding, logo_profile
                    )
                    if boot_hashes["kernel"] != sha256(kernel):
                        raise ValueError("repacked kernel differs after FAT32 installation")
                    if boot_hashes["system"] != sha256(system):
                        raise ValueError("SquashFS differs after FAT32 installation")

                    final_system_root = build_dir / "SYSTEM.final.root"
                    run([
                        "unsquashfs", "-mem", "1G", "-processors", "2",
                        "-no-progress", "-d", final_system_root,
                        build_dir / "SYSTEM.verify.squashfs",
                    ])
                    verify_systemd_inventory(final_system_root)
                    validate_units(final_system_root)
                    if sha256(final_system_root / "usr/share/bootloader/logo.bmp") != \
                            sha256(branding / "kiddos-boot-logo-720.bmp"):
                        raise ValueError("SYSTEM bootloader image does not use the KiddOS logo")
                    if sha256(final_system_root / "usr/config/splash/splash-640.png") != \
                            sha256(branding / "kiddos-boot-logo-640x480.png"):
                        raise ValueError("SYSTEM splash image does not use the KiddOS logo")

                    p2_hash = sha256(storage_raw)
                    p3_hash = sha256(games_raw)
                    if hash_region(image, P2_START * SECTOR, P2_SIZE * SECTOR) != p2_hash:
                        raise ValueError("final STORAGE partition differs from its verified ext4 image")
                    if hash_region(image, SECTOR, P1_START * SECTOR - SECTOR) != \
                            hash_region(STOCK, SECTOR, P1_START * SECTOR - SECTOR):
                        raise ValueError("pre-partition bootloader area changed from the accepted image")
                    validate_assembled_storage(image, build_dir)
                    diagnostic_report = validate_assembled_diagnostics(
                        final_system_root,
                        build_dir / "STORAGE.final.ext4",
                    )
                    copy_sparse(games_raw, games_template)
                    if games_template.stat().st_size != GAMES_TEMPLATE_BYTES or \
                            sha256(games_template) != p3_hash:
                        raise ValueError("standalone GAMES template differs from its verified exFAT source")
                    verify_games_inventory(games_template, games_tree, build_dir)

                    report = [
                        "FAT32: fsck.vfat -n passed on the final extracted RETROPIXEL partition.",
                        f"FAT32: UUID={BOOT_UUID}, label={BOOT_LABEL}; extracted from final image.",
                        "EXT4: e2fsck -fn passed; final image region SHA-256 matches verified filesystem.",
                        f"EXT4: UUID={storage_uuid}, label={STORAGE_LABEL}; ownership/modes verified.",
                        "exFAT: fsck.exfat -n passed on the compact validation template.",
                        f"exFAT validation template: volume GUID={games_uuid}, label={GAMES_LABEL}; larger cards are expanded by host provisioning.",
                        "SquashFS: unsquashfs -s passed on final FAT-installed SYSTEM; full extract validated.",
                        "MBR: raw image contains RETROPIXEL, fixed STORAGE and GAMES.",
                        f"Host provisioning: STORAGE stays at {P2_SIZE} sectors; GAMES starts at sector {P3_START} and may grow to fill actual card capacity.",
                        f"Capacity range: {MIN_CARD_BYTES} bytes minimum through {0xFFFFFFFF * SECTOR} bytes MBR limit.",
                        "Kernel: KERNEL is byte-for-byte identical to the pinned stock file; initramfs is untouched.",
                        "Boot configuration, initramfs splash handoff, bootloader pre-partition bytes, and accepted DTB validated.",
                        "EXT4: feature set exactly matches the stock filesystem's supported baseline; orphan_file is excluded and fsck remains enabled.",
                        "SYSTEM and STORAGE contents are validated in the raw image; GAMES runtime is recoverable from immutable SYSTEM and the separate validation template has no entertainment content.",
                        "Host-provisioned startup: no on-device expansion helper, dependencies or startup gates.",
                        "Physical bootability has not been claimed; owner acceptance remains pending.",
                    ]
                    (out / "filesystem-validation.txt").write_text("\n".join(report) + "\n", encoding="utf-8")
                    (out / "host-provisioning-validation.txt").write_text(
                        "The image contains all three partitions. Host provisioning owns expansion.\n"
                        "The generated and final SYSTEM were checked for absent on-device resize helpers and gates.\n"
                        "Actual SD-card expansion and boot still require physical validation.\n",
                        encoding="utf-8",
                    )
                    (out / "boot-diagnostics-validation.txt").write_text(
                        "\n".join(diagnostic_report) + "\n", encoding="utf-8"
                    )
                    (out / "runtime-inventory.json").write_text(
                        json.dumps(inventory, sort_keys=True, indent=2) + "\n", encoding="utf-8"
                    )
                    shutil.copyfile(SCRIPT_DIR / "OWNED-BOOT-ARCHITECTURE.md",
                                    out / "architecture.md")
                    shutil.copyfile(SCRIPT_DIR / "RUNTIME-ARCHITECTURE.md",
                                    out / "runtime-architecture.md")
                    shutil.copyfile(SCRIPT_DIR / "BOOT-DEPENDENCY-AUDIT.md",
                                    out / "boot-dependency-audit.md")
                    shutil.copyfile(SCRIPT_DIR / "retrieve-boot-diagnostics.sh",
                                    out / "retrieve-boot-diagnostics.sh")
                    os.chmod(out / "retrieve-boot-diagnostics.sh", 0o755)
                    hashes = {
                        "image": sha256(image), "compressed": "",
                        "kernel": boot_hashes["kernel"],
                        "system": boot_hashes["system"],
                        "boot_dtb": boot_hashes["boot_dtb"],
                        "storage": p2_hash,
                        "dtb": EXPECTED["dtb"], "aircrack": EXPECTED["aircrack"],
                        "ui": EXPECTED["ui"], "hardware": EXPECTED["hardware"],
                    }
                    with compressed_image.open("wb") as stream:
                        subprocess.run(
                            ["gzip", "-n", "-1", "-c", str(image)], check=True,
                            stdout=stream,
                        )
                    run(["gzip", "-t", "--", compressed_image])
                    digest = hashlib.sha256()
                    with subprocess.Popen(
                        ["gzip", "-dc", "--", str(compressed_image)],
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                    ) as process:
                        assert process.stdout is not None
                        for chunk in iter(lambda: process.stdout.read(1024 * 1024), b""):
                            digest.update(chunk)
                        stderr = process.stderr.read() if process.stderr else b""
                        status = process.wait(timeout=120)
                    if status != 0 or digest.hexdigest() != hashes["image"]:
                        raise ValueError(f"compressed image failed full decompression verification: {stderr[:400]!r}")
                    hashes["compressed"] = sha256(compressed_image)
                    hashes["games_template"] = sha256(games_template)
                    source_tree_hash = None
                    source_snapshot_hash = None
                    if development_intermediate:
                        inputs = out / "inputs"
                        inputs.mkdir()
                        ui_snapshot = inputs / "accepted-kiddos-ui"
                        shutil.copyfile(UI, ui_snapshot)
                        ui_snapshot.chmod(0o755)
                        if sha256(ui_snapshot) != hashes["ui"]:
                            raise ValueError("preserved development UI input checksum changed")
                        source_tree_hash, source_snapshot_hash = write_source_snapshot(out)
                        hashes["development_ui_input"] = sha256(ui_snapshot)
                        hashes["source_snapshot"] = source_snapshot_hash
                    write_manifest(out, image, compressed_image, games_template,
                                   hashes, inventory, scratch,
                                   development_intermediate=development_intermediate,
                                   logo_profile=logo_profile,
                                   source_tree_hash=source_tree_hash,
                                   source_snapshot_hash=source_snapshot_hash)
                    checksum = out / "SHA256SUMS"
                    checksum_entries = [
                        (hashes["image"], image.name),
                        (hashes["compressed"], compressed_image.name),
                        (hashes["games_template"], games_template.name),
                    ]
                    if development_intermediate:
                        checksum_entries.extend((
                            (hashes["development_ui_input"],
                             "inputs/accepted-kiddos-ui"),
                            (hashes["source_snapshot"], "source-snapshot.tar.gz"),
                        ))
                    checksum.write_text(
                        "".join(f"{digest}  {name}\n"
                                for digest, name in checksum_entries),
                        encoding="ascii",
                    )
                    print("Factory image build and full read-back validation completed.")
                    print(f"Raw image: {image} ({image.stat().st_size} bytes)")
                    print(f"Compressed image: {compressed_image} ({compressed_image.stat().st_size} bytes)")
                    print(f"SHA-256: raw={hashes['image']} compressed={hashes['compressed']}")
                except BaseException:
                    run(["python3", safety, "finish", "--root", SCRATCH_ROOT,
                         "--path", scratch, "--state", "failed", "--keep", "3"])
                    raise
                else:
                    run(["python3", safety, "finish", "--root", SCRATCH_ROOT,
                         "--path", scratch, "--state", "success"])
            finally:
                sys.stdout.flush()
                sys.stderr.flush()
                os.dup2(saved_stdout, 1)
                os.dup2(saved_stderr, 2)
                os.close(saved_stdout)
                os.close(saved_stderr)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--development-intermediate", action="store_true",
                        help="build a separate content-free development image from the current worktree")
    parser.add_argument("--ui-binary", type=Path,
                        help="AArch64 KiddOS UI executable input for this build")
    parser.add_argument("--logo-profile", choices=tuple(LOGO_PROFILES), default="both",
                        help="boot logo stages to retain; the default preserves all stages")
    args = parser.parse_args()
    global UI
    if args.ui_binary is not None:
        UI = args.ui_binary.resolve()
    try:
        build(args.output, development_intermediate=args.development_intermediate,
              logo_profile=args.logo_profile)
        return 0
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"factory image build failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
