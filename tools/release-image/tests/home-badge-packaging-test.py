#!/usr/bin/env python3
"""Check that the approved, transparent Home badge is reproducibly packaged."""

from pathlib import Path
import hashlib
import json
import re
import struct

from PIL import Image

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from gameplay_bezels import theme_runtime_filename

ROOT = Path(__file__).resolve().parents[3]
ASSET = ROOT / "device/working-ui/assets/branding/kiddos-home-badge.png"
TIMEZONE = ROOT / "device/working-ui/defaults/home-timezone.conf"
FACTORY = (ROOT / "tools/release-image/build-owned-boot.py").read_text()
DEVELOPMENT = (ROOT / "tools/release-image/build-development-provisioning.py").read_text()
DEPLOY = (ROOT / "device/working-ui/deploy-kiddos-runtime-blue.sh").read_text()
BEZEL = ROOT / "device/working-ui/assets/bezels/kiddos-minimal-bezel.png"
BEZEL_SVG = ROOT / "device/working-ui/assets/bezels/kiddos-minimal-bezel.svg"
GB_BEZEL = ROOT / "design/kiddos-bezels/gb.png"
BEZEL_MANIFEST = json.loads(
    (ROOT / "design/kiddos-bezels/viewports.json").read_text(encoding="utf-8"))
ACCEPTED_VIEWPORTS = {
    "gb": (0, 36, 720, 648), "gbc": (0, 36, 720, 648),
    "gba": (0, 120, 720, 480), "nes": (0, 90, 720, 540),
    "snes": (0, 90, 720, 540), "genesis": (0, 90, 720, 540),
    "ngp": (0, 18, 720, 684), "ngpc": (0, 18, 720, 684),
    "arcade-horizontal": (0, 90, 720, 540),
    "arcade-vertical": (90, 0, 540, 720),
}
THEME_PALETTE = json.loads(
    (ROOT / "design/kiddos-bezels/theme-palette-preview.json").read_text(
        encoding="utf-8"))
APPROVED_HASHES = ROOT / "design/kiddos-bezels/APPROVED_RUNTIME_ASSETS.sha256"

data = ASSET.read_bytes()
assert data[:8] == b"\x89PNG\r\n\x1a\n", "Home badge must remain a PNG"
assert data[12:16] == b"IHDR", "PNG header is missing IHDR"
width, height = struct.unpack(">II", data[16:24])
assert (width, height) == (540, 180), "optimized badge dimensions changed"
assert data[25] == 6, "Home badge must retain PNG RGBA transparency"
assert width == height * 3, "approved badge aspect ratio changed"
assert 'asset_root / "branding/kiddos-home-badge.png"' in FACTORY
assert '".kiddos-ui-assets/kiddos-home-badge.png"' in FACTORY
assert '".kiddos-ui-assets/kiddos-home-badge.png"' in DEVELOPMENT
PLATFORM_ICONS = ROOT / "device/working-ui/assets/platform-icons/platform-icons.png"
platform_icon_data = PLATFORM_ICONS.read_bytes()
assert platform_icon_data[:8] == b"\x89PNG\r\n\x1a\n"
assert platform_icon_data[25] == 6, "platform icons must retain full-color RGBA"
assert struct.unpack(">II", platform_icon_data[16:24]) == (240, 96)
assert 'asset_root / "platform-icons/platform-icons.png"' in FACTORY
assert '".kiddos-ui-assets/platform-icons.png"' in FACTORY
assert '".kiddos-ui-assets/platform-icons.png"' in DEVELOPMENT
bezel = BEZEL.read_bytes()
assert bezel[:8] == b"\x89PNG\r\n\x1a\n", "gameplay bezel must remain a PNG"
assert bezel[25] == 6, "gameplay bezel must retain alpha transparency"
assert struct.unpack(">II", bezel[16:24]) == (720, 720)
assert 'asset_root / "bezels/kiddos-minimal-bezel.png"' in FACTORY
assert '".kiddos-ui-assets/kiddos-minimal-bezel.png"' in FACTORY
assert '".kiddos-ui-assets/kiddos-minimal-bezel.png"' in DEVELOPMENT
assert GB_BEZEL.is_file(), "approved Game Boy bezel source is missing"
assert struct.unpack(">II", GB_BEZEL.read_bytes()[16:24]) == (720, 720)
assert "bezel_manifest.items()" in FACTORY
assert 'f"kiddos-bezel-{key}.png"' in FACTORY
assert "REPOSITORY / \"design/kiddos-bezels/viewports.json\"" in DEVELOPMENT
assert 'f".kiddos-ui-assets/kiddos-bezel-{key}.png"' in DEVELOPMENT
runtime_theme_paths = set()
for key, entry in BEZEL_MANIFEST.items():
    path = ROOT / "design/kiddos-bezels" / entry["png"]
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"{key} bezel must be a PNG"
    assert data[25] == 6, f"{key} bezel must retain transparency"
    assert struct.unpack(">II", data[16:24]) == (720, 720), \
        f"{key} bezel canvas changed"
    theme_assets = entry.get("theme_assets", {})
    if key == "mastersystem":
        assert not theme_assets, "unsupported Master System assets must remain unchanged"
        continue
    viewport = entry["viewport"]
    assert (viewport["x"], viewport["y"], viewport["width"],
            viewport["height"]) == ACCEPTED_VIEWPORTS[key], \
        f"accepted {key} viewport geometry changed"
    assert set(theme_assets) == set(THEME_PALETTE), \
        f"{key} does not cover all eight existing themes"
    for theme, relative in theme_assets.items():
        themed = ROOT / "design/kiddos-bezels" / relative
        themed_data = themed.read_bytes()
        assert themed_data[25] == 6
        assert struct.unpack(">II", themed_data[16:24]) == (720, 720)
        runtime_path = ".kiddos-ui-assets/" + theme_runtime_filename(
            key, theme)
        assert runtime_path.count("/") == 1, \
            "theme bezels must use updater-compatible flat runtime paths"
        runtime_theme_paths.add(runtime_path)

hash_records = {}
for line in APPROVED_HASHES.read_text(encoding="ascii").splitlines():
    if line and not line.startswith("#"):
        digest, relative = line.split("  ", 1)
        hash_records[relative] = digest
assert len(hash_records) == 91, "approved artwork checksum set is incomplete"
for relative, digest in hash_records.items():
    content = (ROOT / relative).read_bytes()
    assert hashlib.sha256(content).hexdigest() == digest, \
        f"approved source artwork changed: {relative}"

assert len([key for key in BEZEL_MANIFEST if key != "mastersystem"]) == 10
assert sum(len(entry.get("theme_assets", {}))
           for key, entry in BEZEL_MANIFEST.items()
           if key != "mastersystem") == 80
assert len(runtime_theme_paths) == 80

palette_source = (ROOT / "device/working-ui/ui/ThemePalette.hpp").read_text()
renderer_colors = {}
for theme in THEME_PALETTE:
    name_position = palette_source.index(f'"{theme}"',
                                         palette_source.index("static constexpr"))
    start = palette_source.rfind("{{", 0, name_position)
    fields = palette_source[start:name_position]
    colors = [tuple(map(int, value)) for value in re.findall(
        r"\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*255\s*\}",
        fields)]
    assert len(colors) == 10, f"could not read canonical {theme} palette"
    renderer_colors[theme] = {"background": list(colors[0]),
                              "accent": list(colors[3])}
assert renderer_colors == THEME_PALETTE, \
    "supplied theme colors must match KiddOS ThemePalette.hpp"

with Image.open(PLATFORM_ICONS) as icon_atlas:
    assert icon_atlas.mode == "RGBA" and icon_atlas.size == (240, 96)
    for index in range(10):
        cell = icon_atlas.crop(((index % 5) * 48, (index // 5) * 48,
                                (index % 5 + 1) * 48,
                                (index // 5 + 1) * 48))
        assert cell.getchannel("A").getbbox() is not None, \
            f"platform icon cell {index} is empty"
assert "SDL_SetTextureColorMod(ui.platformIcons" not in \
    (ROOT / "device/working-ui/ui/UI.cpp").read_text()
assert 'definition.get("theme_assets", {})' in FACTORY
assert 'definition.get("theme_assets", {})' in DEVELOPMENT
assert "theme_runtime_filename(key, theme_name)" in FACTORY
assert "theme_runtime_filename(key, theme_name)" in DEVELOPMENT
assert "theme_runtime_filename(bezel_key, theme)" in DEPLOY
assert 'findGameplayBezelAssetForTheme(*definition, themeName)' in (
    ROOT / "device/working-ui/services/GameplayViewportResolver.cpp"
).read_text()
assert 'theme.name' in (ROOT / "device/working-ui/services/GameLauncher.cpp").read_text()
assert 'ui.palette.name' in (ROOT / "device/working-ui/screens/ParentScreen.cpp").read_text()
assert BEZEL_SVG.is_file(), "vector source for original gameplay bezel is missing"
assert TIMEZONE.read_text(encoding="ascii") == "America/New_York\n"
assert 'config / "home-timezone.conf"' in FACTORY
assert '"/.config/kiddos/home-timezone.conf": "America/New_York\\n"' in FACTORY
print("PASS: approved full-color icons, all 80 themed bezels, exact viewports and theme palettes are validated and packaged")
