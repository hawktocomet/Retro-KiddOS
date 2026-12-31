#!/usr/bin/env python3
"""Exercise early, bounded diagnostics and the offline STORAGE fallback."""

from __future__ import annotations

import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools/release-image/system/kiddos-boot-diagnostics.py"
sys.path.insert(0, str(SCRIPT.parent))
from kiddos_mountinfo import describe_mount, find_mount, is_expected_mount

SPEC = importlib.util.spec_from_file_location("kiddos_boot_diagnostics", SCRIPT)
assert SPEC and SPEC.loader
DIAG = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(DIAG)
SELECT_LOG_DIR = DIAG.select_log_dir


def require(ok: bool, message: str) -> None:
    if not ok:
        raise AssertionError(message)


def test_runtime() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-diagnostics-test-") as temporary:
        work = Path(temporary)
        log_dir = work / "storage/.kiddos-diagnostics"
        DIAG.LOG_LIMIT = 2048
        DIAG.ROTATIONS = 2
        DIAG.ACTIVE_LOG_DIR = log_dir
        DIAG.boot_id = lambda: "boot-test-1234"
        require(DIAG.append_event("password=do not retain early initramfs failure"),
                "diagnostics could not write to persistent STORAGE")
        text = (log_dir / "factory-boot.log").read_text()
        require("password=[REDACTED]" in text and "do not retain" not in text,
                "credential filter did not redact a diagnostic record")
        safe_identity = DIAG.sanitize(
            "ssid=Private Home service_id=wifi_abcdef123456_managed_psk"
        )
        require("Private Home" not in safe_identity and
                "wifi_abcdef123456_managed_psk" not in safe_identity,
                "Wi-Fi identity leaked into the offline diagnostic")
        require("boot=boot-test-1234" in text, "boot identity is missing")

        DIAG.RUN_DIR = work / "run"
        DIAG.storage_is_mounted = lambda: True
        DIAG.select_log_dir = lambda: setattr(DIAG, "ACTIVE_LOG_DIR", log_dir) or log_dir
        DIAG.run_systemctl = lambda args: (
            "failed=synthetic.service" if args[:1] == ["--failed"] else
            "job=kiddos-home.service" if args[:1] == ["list-jobs"] else
            "ActiveState=failed ExecMainStatus=17 SubState=failed"
        )
        DIAG.run_findmnt = lambda: "storage=/dev/mmcblk0p2 ext4; games=unmounted"
        DIAG.hardware_readiness = lambda: "drm=card0 input=event0 backlight=backlight"
        DIAG.kernel_tail = lambda: "early-kernel-probe-failure"
        DIAG.early_log_tail = lambda: "early-initramfs-mount-event"
        DIAG.journal_tail = lambda: "kiddos-ui error password=hidden"
        DIAG.MONITOR_WINDOW = 35 * 60
        require(DIAG.begin() == 0, "early boot diagnostic initializer returned failure")
        early = (log_dir / "factory-boot.log").read_text()
        require("early-kernel-probe-failure" not in early and
                "early-initramfs-mount-event" not in early,
                "expensive snapshot work ran in the early boot initializer")
        require(DIAG.snapshot() == 0, "systemd snapshot returned failure")
        text = "\n".join(path.read_text() for path in log_dir.glob("factory-boot.log*"))
        require("synthetic.service" in text and "job=kiddos-home.service" in text,
                "failed units or pending jobs were not retained")
        require("games=unmounted" in text and "drm=card0" in text,
                "mount or hardware readiness was not retained")
        require("early-kernel-probe-failure" in text and
                "early-initramfs-mount-event" in text and
                "journal-tail=kiddos-ui error password=[REDACTED]" in text,
                "deferred diagnostics omitted kernel, initramfs, or journal evidence")
        require("kiddos-ui error password=[REDACTED]" in text and "password=hidden" not in text,
                "journal text was not credential-filtered")

        process = DIAG.captured_run(
            "kiddos-ui", [sys.executable, "-c",
                          "import sys; print('synthetic UI startup failure'); sys.exit(17)"]
        )
        require(process == 17, "KiddOS process exit status was not returned")
        text = "\n".join(path.read_text() for path in log_dir.glob("factory-boot.log*"))
        require("synthetic UI startup failure" in text and "process=exited status=17" in text,
                "KiddOS process output or exit status was not recorded")

        for index in range(8):
            DIAG.append_event(f"bounded-record-{index} " + "x" * 1500)
        files = list(log_dir.glob("factory-boot.log*"))
        require(len(files) <= 3 and sum(path.stat().st_size for path in files) <= 3 * DIAG.LOG_LIMIT,
                "diagnostic log rotation is not bounded")

        flash = work / "flash"
        flash.mkdir()
        DIAG.FLASH = flash
        DIAG.FLASH_LOG_DIR = flash / "KIDDOS-DIAGNOSTICS"
        DIAG.ACTIVE_LOG_DIR = None
        DIAG.select_log_dir = SELECT_LOG_DIR
        DIAG.storage_is_mounted = lambda: False
        commands = []

        class Result:
            returncode = 0

        def fake_run(args, **kwargs):
            commands.append(args)
            return Result()

        with patch.object(DIAG.os.path, "ismount", side_effect=lambda path: Path(path) == flash), \
             patch.object(DIAG.subprocess, "run", side_effect=fake_run):
            selected = DIAG.select_log_dir()
            require(selected == DIAG.FLASH_LOG_DIR, "missing STORAGE did not select the FAT fallback")
            require(DIAG.append_event("storage-unmounted fallback evidence"),
                    "FAT fallback could not persist a diagnostic")
            DIAG.restore_flash_read_only()
        require((DIAG.FLASH_LOG_DIR / "factory-boot.log").is_file(),
                "FAT fallback diagnostic file was not created")
        require(any("remount,rw" in command for command in commands) and
                any("remount,ro" in command for command in commands),
                "FAT fallback did not restore the boot partition read-only")


def test_units() -> None:
    units = ROOT / "tools/release-image/system"
    service = (units / "kiddos-boot-diagnostics.service").read_text()
    snapshot = (units / "kiddos-boot-diagnostics-snapshot.service").read_text()
    timer = (units / "kiddos-boot-diagnostics.timer").read_text()
    home = (units / "kiddos-home.service").read_text()
    target = (units / "kiddos.target").read_text()
    journal = (units / "kiddos-journal-storage.service").read_text()
    recovery = (units / "kiddos-offline-network-recovery.service").read_text()
    recovery_program = (units / "kiddos-offline-network-recovery.py").read_text()
    builder = (ROOT / "tools/release-image/build-owned-boot.py").read_text()
    require("Type=exec" in service and "Before=basic.target" in service and
            "WantedBy=sysinit.target" in service,
            "diagnostics do not start early and independently")
    require("RequiresMountsFor" not in service and "Requires=" not in service,
            "diagnostics are gated on STORAGE or KiddOS startup")
    require("Requires=kiddos-boot-diagnostics.service" not in snapshot,
            "periodic snapshots require successful diagnostic initialization")
    require("OnBootSec=60s" in timer and "OnUnitActiveSec=60s" in timer and
            "WantedBy=sysinit.target" in timer,
            "deferred systemd monitoring is not independent of KiddOS Home")
    require("ExecStart=/usr/libexec/kiddos-ui-launch" in home and
            "kiddos-boot-diagnostics" not in home,
            "diagnostic code can gate or replace the SYSTEM KiddOS frontend")
    require("kiddos-boot-diagnostics.timer" not in target,
            "diagnostics depend on KiddOS target completion")
    require("After=var.mount local-fs.target storage.mount" in journal and
            "Before=systemd-journal-flush.service" in journal and
            "RequiresMountsFor" not in journal,
            "persistent journal service lacks direct optional STORAGE ordering or gates boot")
    require("/usr/bin/findmnt" not in (SCRIPT.read_text() +
            (ROOT / "tools/release-image/system/kiddos-journal-storage.py").read_text()),
            "diagnostics still depend on findmnt, which is absent from the shipped system")
    require('"mount status": "describe_mount("' in builder,
            "assembled diagnostics validation does not match the mount-status implementation")
    require("After=kiddos-runtime-integrity.service" in recovery and
            "multi-user.target" not in recovery and "connman.service" not in recovery and
            "ConditionPathExists=/flash/KIDDOS-DIAGNOSTICS/RESTORE-NETWORK" in recovery and
            "ExecStart=/usr/libexec/kiddos-offline-network-recovery" in recovery and
            "kiddos-offline-network-recovery.service" in builder,
            "offline recovery is not installed after network services and runtime verification")
    require("KIDDOS_RESTORE_NETWORK_V1" in recovery_program and
            "wifi-enabled=1" in recovery_program and
            '"sshd.service"' in recovery_program and
            "reboot-required=yes" in recovery_program,
            "offline recovery marker does not restore the local Wi-Fi/SSH path")


def test_mountinfo() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-mountinfo-test-") as temporary:
        root = Path(temporary)
        device_dir = root / "dev"
        uuid_dir = device_dir / "disk/by-uuid"
        uuid_dir.mkdir(parents=True)
        storage_device = device_dir / "mmcblk0p2"
        games_device = device_dir / "mmcblk0p3"
        storage_device.touch()
        games_device.touch()
        (uuid_dir / "storage-test-uuid").symlink_to(storage_device)
        mountinfo = root / "mountinfo"
        mountinfo.write_text(
            f"36 25 179:2 / /storage rw,relatime - ext4 {storage_device} rw\n"
            f"37 25 179:3 / /storage/roms rw,relatime - exfat {games_device} rw\n"
            f"38 25 179:4 / /media/test\\040card ro - vfat /dev/mmcblk0p1 ro\n",
            encoding="utf-8",
        )
        require(is_expected_mount(
            "/storage", "ext4", "storage-test-uuid", mountinfo, uuid_dir
        ), "known STORAGE UUID was not recognized from mountinfo")
        require(not is_expected_mount(
            "/storage", "ext4", "wrong-uuid", mountinfo, uuid_dir
        ), "mount identity accepted the wrong STORAGE UUID")
        require(find_mount("/media/test card", mountinfo)["fstype"] == "vfat",
                "mountinfo escaped mountpoint was not decoded")
        require(describe_mount("/storage/roms", mountinfo).endswith(" exfat"),
                "GAMES mount type was not reported")


if __name__ == "__main__":
    test_runtime()
    test_units()
    test_mountinfo()
    print("PASS: bounded persistent diagnostics, STORAGE failure fallback and early unit ownership")
