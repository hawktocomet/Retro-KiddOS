#!/usr/bin/env python3
"""Guard direct SYSTEM execution, the migration allowlist, and rollback hooks."""

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BUILDER = (ROOT / "tools/release-image/build-owned-boot.py").read_text()
CATALOG = (ROOT / "device/working-ui/services/CatalogLoader.cpp").read_text()
HOME = (ROOT / "tools/release-image/system/kiddos-home.service").read_text()
HARDWARE = (ROOT / "tools/release-image/system/kiddos-hardware.service").read_text()
INTEGRITY = (ROOT / "tools/release-image/system/kiddos-runtime-integrity.py").read_text()
LAUNCH = (ROOT / "tools/release-image/system/kiddos-ui-launch").read_text()
UI = (ROOT / "device/working-ui/ui/UI.cpp").read_text()
PATHS = (ROOT / "device/working-ui/services/RuntimePaths.hpp").read_text()
BUNDLE = (ROOT / "tools/kiddos_os_bundle.py").read_text()

assert "usr/bin/kiddos-ui" in BUILDER
assert "usr/libexec/kiddos-ui-launch" in BUILDER
assert "usr/libexec/kiddos/retropixel-server" in BUILDER
assert "usr/lib/kiddos/libkiddos-system-overlay.so" in BUILDER
assert "usr/share/kiddos/ui-assets" in BUILDER
assert 'runtime.mkdir(parents=True, exist_ok=True)' in BUILDER
assert 'storage / "cores/gambatte_libretro.so"' not in BUILDER
assert '"/usr/lib/libretro"' in CATALOG
assert ".kiddos-ui-assets/games.png" not in BUILDER
assert "ExecStart=/usr/libexec/kiddos-ui-launch" in HOME
assert "EnvironmentFile=-/run/kiddos-runtime-overrides.env" in HOME
assert "ExecStart=/usr/libexec/kiddos/retropixel-server --apply" in HARDWARE
assert "RequiresMountsFor=/storage/roms" not in HARDWARE
assert "SYSTEM_ROOT" in INTEGRITY and "matches_system" in INTEGRITY
assert "failed integrity validation" in INTEGRITY
assert "KIDDOS_UI_EXECUTABLE_OVERRIDE" in INTEGRITY
assert "exec /usr/bin/kiddos-ui" in LAUNCH
assert '"/usr/lib/kiddos/libkiddos-system-overlay.so"' in (
    ROOT / "device/working-ui/services/GameControlOverlayRuntime.hpp"
).read_text()
assert "/usr/share/kiddos/ui-assets" in PATHS
assert "/usr/libexec/kiddos/wifi-helper" in PATHS
assert "/storage/roms/.kiddos-ui-assets" not in UI
assert "FORMAT_V3" in BUNDLE and "REQUIRED_V2" in BUNDLE

legacy = json.loads((ROOT / "tools/release-image/legacy-runtime-v2-inventory.json").read_text())
assert legacy["version"] == 1
assert {item["release"] for item in legacy["files"]} == {
    "pass8-stable-55131e5", "pass9-candidate-green",
    "pass8-themed-overlay-test",
}
for item in legacy["files"]:
    assert item["path"].startswith((".kiddos/", ".kiddos-ui-assets/"))
    assert len(item["sha256"]) == 64

print("PASS: Home, hardware and immutable assets execute from SYSTEM")
print("PASS: fresh provisioning leaves factory Gambatte in SYSTEM and user cores on STORAGE")
print("PASS: only recorded Pass 8/Pass 9 GAMES files are eligible for cleanup")
print("PASS: v2 bundles remain available for Pass 8 rollback")
