#!/usr/bin/env python3
"""Regression coverage for reproducible KiddOS Extlinux and DTB bootargs."""

from pathlib import Path
import runpy
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
BUILDER = runpy.run_path(str(ROOT / "tools/release-image/build-owned-boot.py"))


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def test_extlinux() -> None:
    fixture_dir = ROOT / "tools/release-image/tests/fixtures"
    stock = (fixture_dir / "rk3326-rppocket_v6_0-linux.dtb.stock.conf").read_bytes()
    expected = (fixture_dir / "rk3326-rppocket_v6_0-linux.dtb.nosplash.conf").read_bytes()
    result = BUILDER["with_loglevel"](stock, nosplash=True)
    require(result == expected, "Extlinux args differ from loglevel=4 plus nosplash fixture")
    require(b"loglevel=7" not in result and result.count(b"loglevel=4") == 1,
            "Extlinux command line retained or duplicated the previous loglevel")
    splash_enabled = BUILDER["with_loglevel"](stock)
    require(b"nosplash" not in splash_enabled and b"loglevel=4" in splash_enabled,
            "production Extlinux args disable the initramfs splash logo")
    profiles = BUILDER["LOGO_PROFILES"]
    require(profiles["both"] == {"uboot": True, "kernel": True, "initramfs": True},
            "both-stage benchmark profile changed unexpectedly")
    require(profiles["bootloader-only"] ==
            {"uboot": True, "kernel": False, "initramfs": False},
            "bootloader-only reference profile is not isolated")
    require(profiles["kernel-initramfs-only"] ==
            {"uboot": False, "kernel": True, "initramfs": True},
            "kernel/initramfs reference profile is not isolated")
    require(profiles["none"] ==
            {"uboot": False, "kernel": False, "initramfs": False},
            "no-splash reference profile is not isolated")


def test_dtb_and_reproducibility() -> None:
    source_text = b'''/dts-v1/;
/ {
    chosen {
        bootargs = "console=ttyS0,115200n8 loglevel=7 rootwait";
    };
};
'''
    expected = b'''/dts-v1/;
/ {
    chosen {
        bootargs = "console=ttyS0,115200n8 rootwait loglevel=4";
    };
};
'''
    adjusted = BUILDER["with_dtb_loglevel"](source_text)
    require(adjusted == expected, "DTB bootargs differ from the loglevel=4 fixture")
    with tempfile.TemporaryDirectory(prefix="kiddos-boot-args-test-") as temporary:
        work = Path(temporary)
        source_dts = work / "source.dts"
        adjusted_dts = work / "adjusted.dts"
        first = work / "first.dtb"
        second = work / "second.dtb"
        source_dts.write_bytes(source_text)
        subprocess.run(["dtc", "-I", "dts", "-O", "dtb", "-o", str(first), str(source_dts)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        adjusted_dts.write_bytes(BUILDER["with_dtb_loglevel"](source_text))
        for output in (first, second):
            subprocess.run(["dtc", "-I", "dts", "-O", "dtb", "-o", str(output),
                            str(adjusted_dts)], check=True, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        require(first.read_bytes() == second.read_bytes(),
                "DTB derivation is not reproducible")
        decoded = subprocess.run(["dtc", "-I", "dtb", "-O", "dts", str(first)],
                                 check=True, capture_output=True).stdout
        require(b"loglevel=4" in decoded and b"loglevel=7" not in decoded,
                "compiled DTB does not carry only loglevel=4")


def test_logo_route_profiles() -> None:
    source = b'''/dts-v1/;
/ {
    chosen {
        bootargs = "console=ttyS0,115200n8 loglevel=7 rootwait";
    };
    display-subsystem {
        route {
            route_dsi: route-dsi {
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
    for profile in BUILDER["LOGO_PROFILES"]:
        derived = BUILDER["with_dtb_logo_profile"](source, profile)
        BUILDER["validate_logo_dtb"](derived, profile)
        compiled = BUILDER["with_dtb_loglevel"](derived)
        expected_nosplash = not BUILDER["LOGO_PROFILES"][profile]["initramfs"]
        extlinux = BUILDER["with_loglevel"](b"  APPEND rootwait loglevel=7\n",
                                            nosplash=expected_nosplash)
        require((b"nosplash" in extlinux) == expected_nosplash,
                f"Extlinux splash flag does not match profile {profile}")
        require(b"loglevel=4" in compiled,
                f"DTB profile {profile} dropped loglevel=4")


def test_usb_vbus_handoff_fix() -> None:
    source = b'''/dts-v1/;
/ {
    gpio3: gpio3@ff270000 {
        gpio-controller;
        #gpio-cells = <2>;
    };
    dsi@ff450000 {
        panel@0 {
            compatible = "elida,kd35t133", "simple-panel-dsi";
            vcc5v_en_gpio = <0x97 0x13 0x01>;
            wifi_vcc_en_gpio = <0x66 0x09 0x01>;
            display-timings {
                timing0 { hactive = <0x2d0>; };
            };
        };
    };
};
'''
    adjusted = BUILDER["with_usb_vbus_keep_on"](source)
    BUILDER["validate_usb_vbus_dtb"](adjusted)
    require(b"wifi_vcc_en_gpio = <0x66 0x09 0x01>;" in adjusted,
            "DTB derivation changed the unrelated vendor Wi-Fi GPIO property")
    with tempfile.TemporaryDirectory(prefix="kiddos-vbus-dtb-test-") as temporary:
        work = Path(temporary)
        original = work / "original.dts"
        first_source = work / "first.dts"
        second_source = work / "second.dts"
        first = work / "first.dtb"
        second = work / "second.dtb"
        original.write_bytes(source)
        for text_path, output in ((first_source, first),
                                  (second_source, second)):
            text_path.write_bytes(
                BUILDER["with_usb_vbus_keep_on"](original.read_bytes()))
            subprocess.run(["dtc", "-I", "dts", "-O", "dtb", "-o",
                            str(output), str(text_path)], check=True,
                           capture_output=True)
        require(first.read_bytes() == second.read_bytes(),
                "USB VBUS DTB derivation is not reproducible")
        decoded = subprocess.run(["dtc", "-I", "dtb", "-O", "dts",
                                  str(first)], check=True,
                                 capture_output=True).stdout
        BUILDER["validate_usb_vbus_dtb"](decoded)
    try:
        BUILDER["with_usb_vbus_keep_on"](
            source.replace(b"0x13 0x01", b"0x12 0x01"))
    except ValueError as error:
        require("GPIO3 line 19" in str(error),
                "unexpected error for a changed VBUS pin mapping")
    else:
        raise AssertionError("DTB derivation accepted an unexpected VBUS pin")


if __name__ == "__main__":
    test_extlinux()
    test_dtb_and_reproducibility()
    test_logo_route_profiles()
    test_usb_vbus_handoff_fix()
    print("PASS: boot arguments and the USB VBUS/DRM handoff DTB are reproducible")
