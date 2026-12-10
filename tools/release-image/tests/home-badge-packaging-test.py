#!/usr/bin/env python3
"""Check that the approved, transparent Home badge is reproducibly packaged."""

from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[3]
ASSET = ROOT / "device/working-ui/assets/branding/kiddos-home-badge.png"
TIMEZONE = ROOT / "device/working-ui/defaults/home-timezone.conf"
FACTORY = (ROOT / "tools/release-image/build-owned-boot.py").read_text()
DEVELOPMENT = (ROOT / "tools/release-image/build-development-provisioning.py").read_text()
BEZEL = ROOT / "device/working-ui/assets/bezels/kiddos-minimal-bezel.png"
BEZEL_SVG = ROOT / "device/working-ui/assets/bezels/kiddos-minimal-bezel.svg"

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
bezel = BEZEL.read_bytes()
assert bezel[:8] == b"\x89PNG\r\n\x1a\n", "gameplay bezel must remain a PNG"
assert bezel[25] == 6, "gameplay bezel must retain alpha transparency"
assert struct.unpack(">II", bezel[16:24]) == (720, 720)
assert 'asset_root / "bezels/kiddos-minimal-bezel.png"' in FACTORY
assert '".kiddos-ui-assets/kiddos-minimal-bezel.png"' in FACTORY
assert '".kiddos-ui-assets/kiddos-minimal-bezel.png"' in DEVELOPMENT
assert BEZEL_SVG.is_file(), "vector source for original gameplay bezel is missing"
assert TIMEZONE.read_text(encoding="ascii") == "America/New_York\n"
assert 'config / "home-timezone.conf"' in FACTORY
assert '"/.config/kiddos/home-timezone.conf": "America/New_York\\n"' in FACTORY
print("PASS: approved badge and US/Eastern Home timezone are reproducibly packaged")
