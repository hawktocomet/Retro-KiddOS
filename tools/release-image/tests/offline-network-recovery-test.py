#!/usr/bin/env python3
"""Exercise the opt-in offline Wi-Fi/SSH recovery against temporary files."""

from __future__ import annotations

import hashlib
import importlib.util
import os
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools/release-image/system/kiddos-offline-network-recovery.py"
sys.path.insert(0, str(SCRIPT.parent))
SPEC = importlib.util.spec_from_file_location("kiddos_offline_network_recovery", SCRIPT)
assert SPEC and SPEC.loader
RECOVERY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RECOVERY)


def require(ok: bool, message: str) -> None:
    if not ok:
        raise AssertionError(message)


def write_program(path: Path, call_log: Path) -> None:
    path.write_text(
        "#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"$RECOVERY_CALL_LOG\"\n",
        encoding="utf-8",
    )
    path.chmod(0o755)


def test_recovery_and_idempotency() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-offline-recovery-test-") as temporary:
        root = Path(temporary)
        flash = root / "flash"
        storage = root / "storage"
        flash_diagnostics = flash / "KIDDOS-DIAGNOSTICS"
        flash_diagnostics.mkdir(parents=True)
        marker = flash_diagnostics / "RESTORE-NETWORK"
        marker.write_text("KIDDOS_RESTORE_NETWORK_V1\nrequest-id=test-1\n", encoding="ascii")

        dev = root / "dev"
        uuid_dir = dev / "disk/by-uuid"
        uuid_dir.mkdir(parents=True)
        boot_device = dev / "mmcblk-testp1"
        storage_device = dev / "mmcblk-testp2"
        boot_device.touch()
        storage_device.touch()
        boot_uuid = "boot-test-uuid"
        storage_uuid = "storage-test-uuid"
        (uuid_dir / boot_uuid).symlink_to(boot_device)
        (uuid_dir / storage_uuid).symlink_to(storage_device)
        mountinfo = root / "mountinfo"
        mountinfo.write_text(
            f"36 25 179:1 / {flash} ro - vfat {boot_device} ro\n"
            f"37 25 179:2 / {storage} rw - ext4 {storage_device} rw\n",
            encoding="utf-8",
        )

        state = storage / RECOVERY.STATE_RELATIVE
        state.mkdir(parents=True)
        for name in ("attempt", "healthy", "clean", "wifi-fail-count"):
            (state / name).write_text("stale", encoding="ascii")
        module = storage / RECOVERY.AIRCRACK_RELATIVE
        module.parent.mkdir(parents=True)
        module.write_bytes(b"test module payload")
        module_hash = hashlib.sha256(module.read_bytes()).hexdigest()
        (state / "aircrack.sha256").write_text(module_hash + "\n", encoding="ascii")

        config = storage / RECOVERY.WIFI_PREFERENCE_RELATIVE
        config.parent.mkdir(parents=True)
        config.write_text("wifi-enabled=0\n", encoding="ascii")
        profile = storage / ".cache/connman/wifi_profile_test"
        profile.parent.mkdir(parents=True)
        profile.write_text("preserve-this-profile\n", encoding="ascii")

        calls = root / "calls.log"
        systemctl = root / "systemctl"
        connmanctl = root / "connmanctl"
        diagnostics = root / "diagnostics"
        write_program(systemctl, calls)
        write_program(connmanctl, calls)
        write_program(diagnostics, calls)
        os.environ["RECOVERY_CALL_LOG"] = str(calls)

        RECOVERY.FLASH = flash
        RECOVERY.STORAGE = storage
        RECOVERY.MOUNTINFO = mountinfo
        RECOVERY.UUID_DIR = uuid_dir
        RECOVERY.BOOT_UUID = boot_uuid
        RECOVERY.STORAGE_UUID = storage_uuid
        RECOVERY.MARKER = marker
        RECOVERY.SYSTEMCTL = systemctl
        RECOVERY.CONNMANCTL = connmanctl
        RECOVERY.MOUNT = systemctl
        RECOVERY.SYNC = systemctl
        RECOVERY.DIAGNOSTICS = diagnostics
        RECOVERY.AIRCRACK_SHA = module_hash

        require(RECOVERY.main() == 0, "valid offline recovery request failed")
        require(config.read_text() == "wifi-enabled=1\n",
                "offline recovery did not enable the Wi-Fi preference")
        require((state / "desired").read_text() == "aircrack\n",
                "validated wireless module was not re-armed")
        require((storage / RECOVERY.DONE_RELATIVE).read_text() == "test-1\n",
                "recovery request was not recorded for idempotency")
        require(profile.read_text() == "preserve-this-profile\n",
                "offline recovery modified the saved ConnMan profile")
        require(not marker.exists(),
                "successfully consumed recovery marker remains armed for every boot")
        require(not any((state / name).exists()
                        for name in ("attempt", "healthy", "clean", "wifi-fail-count")),
                "stale wireless boot state was not cleared before re-arming")
        call_text = calls.read_text()
        require("start iptables.service" in call_text and
                "start dbus.service network-base.service connman.service" in call_text and
                "kiddos-wifi-policy.service" in call_text and
                "rpp-wireless-health.timer" in call_text and
                "enable wifi" in call_text and
                "-o remount,rw" in call_text and
                "-o remount,ro" in call_text and
                "-f " in call_text,
                "offline recovery did not start the firewall and requested network stack")
        require(not any("systemctl reboot" in line or line.strip() == "reboot"
                        for line in call_text.splitlines()),
                "offline recovery rebooted without a local user action")

        calls.write_text("", encoding="utf-8")
        require(RECOVERY.main() == 0, "repeated recovery request failed")
        require(calls.read_text().strip() == "",
                "consumed recovery marker caused repeated startup work")

        # If writing the completion record succeeded but consuming the FAT
        # marker did not, a later boot must restore runtime services again.
        marker.write_text("KIDDOS_RESTORE_NETWORK_V1\nrequest-id=test-1\n",
                          encoding="ascii")
        calls.write_text("", encoding="utf-8")
        require(RECOVERY.main() == 0,
                "replayed recovery request did not restore this boot")
        replay = calls.read_text(encoding="utf-8")
        require("start iptables.service" in replay and
                "start dbus.service network-base.service connman.service" in replay and
                "enable wifi" in replay and not marker.exists(),
                "completed recovery record skipped current-boot services")

        calls.write_text("", encoding="utf-8")
        require(RECOVERY.main() == 0, "consumed replayed request failed")
        require(calls.read_text().strip() == "",
                "replayed marker remained active after successful recovery")


def test_wrong_boot_volume_is_ignored() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-offline-recovery-volume-test-") as temporary:
        root = Path(temporary)
        flash = root / "flash"
        storage = root / "storage"
        marker = flash / "KIDDOS-DIAGNOSTICS/RESTORE-NETWORK"
        marker.parent.mkdir(parents=True)
        marker.write_text("KIDDOS_RESTORE_NETWORK_V1\nrequest-id=test-2\n", encoding="ascii")
        dev = root / "dev"
        uuid_dir = dev / "disk/by-uuid"
        uuid_dir.mkdir(parents=True)
        wrong_boot = dev / "not-the-boot-volume"
        storage_device = dev / "storage-device"
        wrong_boot.touch()
        storage_device.touch()
        (uuid_dir / "expected-storage").symlink_to(storage_device)
        mountinfo = root / "mountinfo"
        mountinfo.write_text(
            f"36 25 179:1 / {flash} ro - vfat {wrong_boot} ro\n"
            f"37 25 179:2 / {storage} rw - ext4 {storage_device} rw\n",
            encoding="utf-8",
        )
        calls = root / "calls.log"
        program = root / "program"
        write_program(program, calls)
        os.environ["RECOVERY_CALL_LOG"] = str(calls)
        RECOVERY.FLASH = flash
        RECOVERY.STORAGE = storage
        RECOVERY.MOUNTINFO = mountinfo
        RECOVERY.UUID_DIR = uuid_dir
        RECOVERY.BOOT_UUID = "expected-boot"
        RECOVERY.STORAGE_UUID = "expected-storage"
        RECOVERY.MARKER = marker
        RECOVERY.SYSTEMCTL = program
        RECOVERY.CONNMANCTL = program
        RECOVERY.DIAGNOSTICS = program
        require(RECOVERY.main() == 0, "wrong-volume marker should be ignored cleanly")
        require(not calls.exists(), "recovery acted on a non-KiddOS boot partition")
        require(not storage.exists() or not any(storage.iterdir()),
                "wrong-volume marker modified persistent storage")


def test_missing_marker_is_ignored() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-offline-recovery-no-marker-") as temporary:
        root = Path(temporary)
        flash = root / "flash"
        storage = root / "storage"
        flash.mkdir()
        storage.mkdir()
        dev = root / "dev"
        uuid_dir = dev / "disk/by-uuid"
        uuid_dir.mkdir(parents=True)
        boot_device = dev / "boot-device"
        storage_device = dev / "storage-device"
        boot_device.touch()
        storage_device.touch()
        (uuid_dir / "expected-boot").symlink_to(boot_device)
        (uuid_dir / "expected-storage").symlink_to(storage_device)
        mountinfo = root / "mountinfo"
        mountinfo.write_text(
            f"36 25 179:1 / {flash} ro - vfat {boot_device} ro\n"
            f"37 25 179:2 / {storage} rw - ext4 {storage_device} rw\n",
            encoding="utf-8",
        )
        calls = root / "calls.log"
        program = root / "program"
        write_program(program, calls)
        os.environ["RECOVERY_CALL_LOG"] = str(calls)
        RECOVERY.FLASH = flash
        RECOVERY.STORAGE = storage
        RECOVERY.MOUNTINFO = mountinfo
        RECOVERY.UUID_DIR = uuid_dir
        RECOVERY.BOOT_UUID = "expected-boot"
        RECOVERY.STORAGE_UUID = "expected-storage"
        RECOVERY.MARKER = flash / "KIDDOS-DIAGNOSTICS/RESTORE-NETWORK"
        RECOVERY.SYSTEMCTL = program
        RECOVERY.CONNMANCTL = program
        RECOVERY.DIAGNOSTICS = program
        require(RECOVERY.main() == 0, "missing recovery marker should be ignored cleanly")
        require(not calls.exists(), "network commands ran without a recovery marker")


if __name__ == "__main__":
    test_recovery_and_idempotency()
    test_wrong_boot_volume_is_ignored()
    test_missing_marker_is_ignored()
    print("PASS: offline recovery validates volume identity, skips absent markers, preserves profiles and is idempotent")
