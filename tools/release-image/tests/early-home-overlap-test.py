#!/usr/bin/env python3
"""Protect mount-ready Home startup from global local-fs and udev waits."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SYSTEM = ROOT / "tools/release-image/system"
BUILDER = (ROOT / "tools/release-image/build-owned-boot.py").read_text()
HARDWARE = (SYSTEM / "kiddos-hardware.service").read_text()
HOME = (SYSTEM / "kiddos-home.service").read_text()
INTEGRITY = (SYSTEM / "kiddos-runtime-integrity.service").read_text()
APP = (ROOT / "device/working-ui/app/Application.cpp").read_text()
HOTPLUG = (ROOT / "device/working-ui/services/JoystickHotplug.hpp").read_text()

assert "RequiresMountsFor=/storage /tmp" in HARDWARE
assert "RequiresMountsFor=/storage/roms /tmp" in HOME
assert "Requires=kiddos-runtime-integrity.service" in HARDWARE
hardware_after = next(line for line in HARDWARE.splitlines()
                      if line.startswith("After="))
assert "kiddos-runtime-integrity.service" in hardware_after
assert "systemd-modules-load.service" in hardware_after
assert "systemd-udevd.service" in hardware_after
assert "systemd-udev-trigger.service" not in HARDWARE
assert "After=local-fs.target" not in HARDWARE + HOME
assert "Requires=kiddos-hardware.service" in HOME
assert "Wants=kiddos-journal-storage.service" in HOME
assert "kiddos-journal-storage.service" in HOME
assert 'unit_link(rootfs, "local-fs.target.wants", "kiddos-home.service")' in BUILDER
assert 'unit_link(rootfs, "sysinit.target.wants", "kiddos-home.service")' not in BUILDER
assert "SDL_Init(SDL_INIT_VIDEO)" in (ROOT / "device/working-ui/ui/UI.cpp").read_text()
assert "SDL_InitSubSystem(SDL_INIT_JOYSTICK)" in (ROOT / "device/working-ui/ui/UI.cpp").read_text()
assert "SDL_JOYDEVICEADDED" in HOTPLUG and "SDL_JOYDEVICEREMOVED" in HOTPLUG
assert "handleJoystickHotplug(event, ui.joystick)" in APP
assert "WantedBy=sysinit.target" in INTEGRITY
JOURNAL = (SYSTEM / "kiddos-journal-storage.service").read_text()
assert "After=var.mount storage.mount" in JOURNAL
assert "Before=systemd-journal-flush.service" in JOURNAL
assert "local-fs.target" not in JOURNAL

print("PASS: Home starts from verified STORAGE/GAMES and /tmp readiness")
print("PASS: Home can overlap udev coldplug and recovers late controller arrival")
