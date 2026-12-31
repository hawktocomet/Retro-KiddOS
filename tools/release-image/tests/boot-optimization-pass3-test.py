#!/usr/bin/env python3
"""Protect early runtime verification and parallel first-frame startup."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
SYSTEM = ROOT / "tools/release-image/system"
BUILDER = (ROOT / "tools/release-image/build-owned-boot.py").read_text()
APP = (ROOT / "device/working-ui/app/Application.cpp").read_text()
TARGET = (SYSTEM / "kiddos.target").read_text()
INTEGRITY = (SYSTEM / "kiddos-runtime-integrity.service").read_text()
HARDWARE = (SYSTEM / "kiddos-hardware.service").read_text()
HOME = (SYSTEM / "kiddos-home.service").read_text()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


require("DefaultDependencies=no" in INTEGRITY and
        "Before=basic.target" in INTEGRITY and
        "WantedBy=sysinit.target" in INTEGRITY and
        "After=local-fs.target" not in INTEGRITY and
        "RequiresMountsFor=/storage" in INTEGRITY and
        "RequiresMountsFor=/storage/roms" not in INTEGRITY,
        "runtime verification is not started as soon as its STORAGE dependency is ready")
require("Requires=kiddos-runtime-integrity.service" in HARDWARE and
        "systemd-modules-load.service" in HARDWARE and
        "systemd-udevd.service" in HARDWARE and
        "systemd-udev-trigger.service" not in HARDWARE,
        "hardware initialization does not retain module and udev daemon readiness")
require("Requires=kiddos-hardware.service" in HOME,
        "Home can start before hardware initialization")
require("Wants=kiddos-runtime-integrity.service" not in TARGET,
        "runtime verification remains deferred to KiddOS target")
require('unit_link(rootfs, "sysinit.target.wants", "kiddos-runtime-integrity.service")' in BUILDER and
        'sysinit_wants / "kiddos-runtime-integrity.service"' in BUILDER,
        "image builder does not enable and validate mount-ready runtime verification")
require('unit_link(rootfs, "local-fs.target.wants", "storage-roms.mount")' in BUILDER and
        "After=storage.mount" in (ROOT / "tools/release-image/system/storage-roms.mount").read_text() and
        "After=local-fs.target" not in (ROOT / "tools/release-image/system/storage-roms.mount").read_text(),
        "GAMES mount still waits for unrelated local filesystems")
require('unit_link(rootfs, "sysinit.target.wants", "kiddos-hardware.service")' in BUILDER and
        'unit_link(rootfs, "local-fs.target.wants", "kiddos-home.service")' in BUILDER and
        "RequiresMountsFor=/storage /tmp" in HARDWARE and
        "RequiresMountsFor=/storage/roms /tmp" in HOME and
        "After=local-fs.target" not in HARDWARE and
        "After=local-fs.target" not in HOME,
        "Home startup does not overlap unrelated sysinit work while retaining exact mount and integrity gates")

async_start = APP.index("std::async(std::launch::async")
ui_open = APP.index("if (!openUI(ui, false, initialUI)) return 1;", async_start)
scan_join = APP.index("catalogScan.get()", ui_open)
grid_sync = APP.index("syncGameGrid();", scan_join)
require(async_start < ui_open < scan_join < grid_sync,
        "UI initialization and catalog scan are not safely overlapped")
require('logBootTiming("first-interactive-home-frame")' in APP and
        APP.index('drawHome(ui, homeSelected);') <
        APP.index('logBootTiming("first-interactive-home-frame")'),
        "interactive Home timing is recorded before a real Home frame is drawn")
require('"runtime-integrity profile_ms "' in
        (SYSTEM / "kiddos-runtime-integrity.py").read_text(),
        "runtime integrity does not expose phase timing")

ui_source = (ROOT / "device/working-ui/ui/UI.cpp").read_text()
window_create = ui_source.index("SDL_CreateWindow(")
renderer_create = ui_source.index("SDL_CreateRenderer(", window_create)
home_icons = ui_source.index("loadHomeIcons(ui)", renderer_create)
require(window_create < renderer_create < home_icons,
        "SDL startup no longer initializes the renderer before Home assets")
require("bootLogo" not in ui_source and "kiddos-boot-logo-720.png" not in ui_source,
        "SDL still decodes and uploads a duplicate splash on the Home critical path")
require("nosplash=not profile[\"initramfs\"]" in BUILDER and
        'parser.add_argument("--logo-profile"' in BUILDER,
        "image builder cannot select and validate splash stages without changing Home ordering")

print("PASS: runtime integrity and GAMES mount start from their exact storage dependencies")
print("PASS: initial UI setup overlaps catalog work and Home timing follows a real draw")
print("PASS: runtime integrity emits phase timings")
