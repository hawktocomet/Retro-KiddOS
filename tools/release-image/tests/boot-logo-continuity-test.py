#!/usr/bin/env python3
"""Guard the native-size logo handoffs without starting a DRM client."""

from pathlib import Path
import runpy


ROOT = Path(__file__).resolve().parents[3]
BUILDER = runpy.run_path(str(ROOT / "tools/release-image/build-owned-boot.py"))
UI = (ROOT / "device/working-ui/ui/UI.cpp").read_text()
HOOK = (ROOT / "tools/release-image/post-sysroot.sh").read_text()
SHUTDOWN = (ROOT / "tools/release-image/system/kiddos-shutdown-logo.service").read_text()
BUILD = (ROOT / "tools/release-image/build-owned-boot.py").read_text()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


dts = b'''/dts-v1/;
/ {
    display-subsystem {
        route {
            route_dsi: route-dsi {
                status = "okay";
                logo,uboot = "logo.bmp";
                logo,kernel = "logo_kernel.bmp";
                logo,mode = "center";
                logo,rotate = <0x03>;
            };
        };
        panel@0 {
            display-timings {
                timing0 {
                    hactive = <0x2d0>;
                    vactive = <0x2d0>;
                };
            };
        };
    };
};
'''
BUILDER["validate_logo_dtb"](dts)
for wrong in (dts.replace(b'logo_kernel.bmp', b'wrong.bmp'),
              dts.replace(b'vactive = <0x2d0>', b'vactive = <0x1e0>')):
    try:
        BUILDER["validate_logo_dtb"](wrong)
    except ValueError:
        pass
    else:
        raise AssertionError("a mismatched logo asset or panel resolution was accepted")

for profile in BUILDER["LOGO_PROFILES"]:
    configured = BUILDER["with_dtb_logo_profile"](dts, profile)
    BUILDER["validate_logo_dtb"](configured, profile)

logo = "/usr/share/kiddos-release/branding/kiddos-boot-logo-720.png"
require(logo not in UI and "bootLogo" not in UI,
        "SDL still decodes and uploads a duplicate splash on the Home critical path")
window = UI.index("SDL_CreateWindow(")
renderer = UI.index("SDL_CreateRenderer(", window)
home_assets = UI.index("loadHomeIcons(ui)", renderer)
require(window < renderer < home_assets,
        "SDL renderer setup no longer proceeds directly to Home assets")

require("SPLASHIMAGE=\"$KIDDOS_SPLASH\"" in HOOK and logo in HOOK,
        "initramfs post-sysroot hook does not select the same 720x720 logo")
require('if profile["kernel"]:' in BUILD and
        '(branding / "kiddos-boot-logo-720.bmp", "a:logo_kernel.bmp")' in BUILD,
        "builder cannot include or omit the DTB-referenced kernel handoff bitmap by profile")

require("After=kiddos-home.service" in SHUTDOWN and
        "Before=shutdown.target" in SHUTDOWN and
        f"ExecStart=/usr/bin/magick {logo} bgra:/dev/fb0" in SHUTDOWN and
        "sleep " not in SHUTDOWN and "drm" not in SHUTDOWN.lower(),
        "shutdown logo is delayed or competes for DRM ownership")
require('unit_link(rootfs, "shutdown.target.wants", "kiddos-shutdown-logo.service")' in BUILD,
        "image builder does not enable the shutdown logo service")

print("PASS: selectable logo stages preserve the native KiddOS brand and shutdown logo")
