#!/usr/bin/env python3
"""Guard direct SYSTEM installation and RetroArch injection of the game overlay."""

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LAUNCHER = (ROOT / "device/working-ui/services/GameLauncher.cpp").read_text()
RUNTIME = (ROOT / "device/working-ui/services/GameControlOverlayRuntime.hpp").read_text()
SESSION = (ROOT / "device/working-ui/services/GameControlCardSession.hpp").read_text()
BUILDER = (ROOT / "tools/release-image/build-owned-boot.py").read_text()
BUILD = (ROOT / "tools/release-image/build.sh").read_text()
OVERLAY_BUILD = (ROOT / "tools/release-image/build-overlay-update.sh").read_text()
BUNDLE = (ROOT / "tools/kiddos_os_bundle.py").read_text()
INTEGRITY = (ROOT / "tools/release-image/system/kiddos-runtime-integrity.py").read_text()
UI_WRAPPER = (ROOT / "tools/release-image/system/kiddos-ui-launch").read_text()
HARDWARE = (ROOT / "device/hardware-service/main.cpp").read_text()

assert '"/usr/lib/kiddos/libkiddos-system-overlay.so"' in RUNTIME
assert '"/storage/roms/.kiddos/libkiddos-system-overlay.so"' not in LAUNCHER
assert "activationStatus" in SESSION
assert "disable-game-system-overlay" not in RUNTIME
assert 'setenv("KIDDOS_CONTROL_CARD", cardPath, 1)' in RUNTIME
assert "configureChildEnvironment" in SESSION
assert "execWithGameControlOverlay" in LAUNCHER
assert "return execv(executable, arguments)" in SESSION
assert 'exec "$KIDDOS_UI_EXECUTABLE_OVERRIDE"' in UI_WRAPPER
assert "exec /usr/bin/kiddos-ui" in UI_WRAPPER
assert "env -i" not in UI_WRAPPER and "unset LD_PRELOAD" not in UI_WRAPPER
assert "loaded=yes" in LAUNCHER and "library-absent-after-loader-grace" in LAUNCHER
assert "GameplayOverlayLoadTracker" in LAUNCHER
assert "overlayLoadTracker.shouldCheck(now)" in LAUNCHER
assert "sendAudioState();" not in HARDWARE[
    HARDWARE.index('"PREPARE_GAME_AUDIO"'):HARDWARE.index('"RELOAD_BRIGHTNESS"')]
assert "fallback=retroarch-overlay-sequence" in LAUNCHER
assert "install(GAME_OVERLAY," in BUILDER
assert '"usr/lib/kiddos/libkiddos-system-overlay.so"' in BUILDER
assert "build-system-overlay-hook.sh" in BUILD
assert "KIDDOS_EXPECTED_GAME_OVERLAY_SHA256" in BUILD
assert "KIDDOS_TEST_GAME_OVERLAY" not in BUILD
assert "KIDDOS_TEST_GAME_OVERLAY" not in BUILDER
assert "KIDDOS_TEST_GAME_OVERLAY" not in OVERLAY_BUILD
assert "default-on" in SESSION
assert "experimental-game-system-overlay" not in BUILDER
assert "'.kiddos/libkiddos-system-overlay.so'" in BUNDLE
assert "KIDDOS_UI_EXECUTABLE_OVERRIDE" in INTEGRITY
assert "if (volume_ready && volume.poll())" in HARDWARE
assert 'writeBacklight(brightnessPercent, "brightness button", handler)' in HARDWARE
assert 'KiddosControl::sendUiMessage(message)' in HARDWARE
assert "while (controls.receive(controlEvent))" in LAUNCHER
assert "systemControl.update(controlEvent, holdNow)" in LAUNCHER
assert 'sendRetroArchCommand(commandFd, "SHOW_MSG "' in LAUNCHER
assert "SelectHoldOverlaySequence" in LAUNCHER

allowlist = json.loads((ROOT / "tools/release-image/legacy-runtime-v2-inventory.json").read_text())
hook = [item for item in allowlist["files"]
        if item["path"] == ".kiddos/libkiddos-system-overlay.so"]
assert hook == [{
    "mode": 0o755,
    "path": ".kiddos/libkiddos-system-overlay.so",
    "release": "pass8-themed-overlay-test",
    "sha256": "22f9c9b18ccb91876e1d0148f1babf0be008766d4cdbdcdc09ed61473fedac4f",
    "size": 72544,
}]

print("PASS: production RetroArch overlay injection is default-on from SYSTEM")
print("PASS: marker-free activation and RetroArch overlay-sequence fallback remains")
print("PASS: early audio preparation cannot consume the overlay's first load check")
print("PASS: exact Pass 8 overlay copies can be removed without touching custom files")
