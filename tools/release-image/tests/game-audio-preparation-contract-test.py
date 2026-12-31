#!/usr/bin/env python3
"""Keep RetroArch launch behind the verified parent audio policy."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LAUNCHER = (ROOT / "device/working-ui/services/GameLauncher.cpp").read_text()
CLIENT = (ROOT / "device/working-ui/services/HardwareServiceClient.hpp").read_text()
HARDWARE = (ROOT / "device/hardware-service/main.cpp").read_text()
VOLUME = (ROOT / "device/hardware-service/VolumeController.cpp").read_text()
OUTPUT_PLAN = (ROOT / "device/shared/AudioOutputPolicy.hpp").read_text()

assert "prepareGameplayAudio()" in LAUNCHER
assert LAUNCHER.index("prepareGameplayAudio()") < LAUNCHER.index("fork()")
assert "PREPARE_GAME_AUDIO" in CLIENT
assert "GAME_AUDIO_READY" in CLIENT and "GAME_AUDIO_FAILED" in HARDWARE
assert "volume.prepareForPlayback()" in HARDWARE
audio_request = HARDWARE[HARDWARE.index('"PREPARE_GAME_AUDIO"'):HARDWARE.index('"RELOAD_BRIGHTNESS"')]
assert "sendAudioState()" not in audio_request
assert "bool VolumeController::prepareForPlayback()" in VOLUME
assert "applyPolicy(true)" in VOLUME
assert "path_enabled_ &&" in VOLUME and "!forceGuardedTransition" in VOLUME
assert "MuteGuard" in OUTPUT_PLAN and "VerifyMixer" in OUTPUT_PLAN
assert "UnmuteGuard" in OUTPUT_PLAN

print("PASS: production gameplay launches only after safe audio is verified")
