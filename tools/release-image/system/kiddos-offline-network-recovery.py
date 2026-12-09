#!/usr/bin/env python3
"""Apply an explicit FAT-marker Wi-Fi and SSH recovery without SSH access."""

from __future__ import annotations

import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys

from kiddos_mountinfo import is_expected_mount


STORAGE = Path(os.environ.get("KIDDOS_RECOVERY_STORAGE", "/storage"))
FLASH = Path(os.environ.get("KIDDOS_RECOVERY_FLASH", "/flash"))
MOUNTINFO = Path(os.environ.get(
    "KIDDOS_RECOVERY_MOUNTINFO", "/proc/self/mountinfo"
))
UUID_DIR = Path(os.environ.get(
    "KIDDOS_RECOVERY_UUID_DIR", "/dev/disk/by-uuid"
))
BOOT_UUID = os.environ.get("KIDDOS_RECOVERY_BOOT_UUID", "1212-3801")
STORAGE_UUID = os.environ.get(
    "KIDDOS_RECOVERY_STORAGE_UUID", "66a1cba6-bd6c-4d85-8545-c508246ae2ee"
)
AIRCRACK_SHA = os.environ.get(
    "KIDDOS_RECOVERY_AIRCRACK_SHA",
    "2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf",
)
MARKER = Path(os.environ.get(
    "KIDDOS_RECOVERY_MARKER", FLASH / "KIDDOS-DIAGNOSTICS/RESTORE-NETWORK"
))
DIAGNOSTICS = Path(os.environ.get(
    "KIDDOS_RECOVERY_DIAGNOSTICS", "/usr/libexec/kiddos-boot-diagnostics"
))
SYSTEMCTL = Path(os.environ.get("KIDDOS_RECOVERY_SYSTEMCTL", "/usr/bin/systemctl"))
CONNMANCTL = Path(os.environ.get("KIDDOS_RECOVERY_CONNMANCTL", "/usr/bin/connmanctl"))
AIRCRACK_RELATIVE = Path(
    ".config/rpp-wireless-persist/overlays/aircrack/lib/modules/4.4.189/"
    "kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
)
STATE_RELATIVE = Path(".config/rpp-wireless-persist")
WIFI_PREFERENCE_RELATIVE = Path(".config/kiddos/wifi-enabled.conf")
DONE_RELATIVE = Path(".config/kiddos/offline-network-recovery.last-request")
REQUEST_ID = re.compile(r"^[A-Za-z0-9._-]{1,32}$")
MARKER_HEADER = "KIDDOS_RESTORE_NETWORK_V1"


def emit(message: str) -> None:
    try:
        subprocess.run(
            [str(DIAGNOSTICS), "event", message],
            check=False,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            timeout=2,
        )
    except (OSError, subprocess.TimeoutExpired):
        pass


def atomic_write(path: Path, contents: str) -> None:
    try:
        path.relative_to(STORAGE)
    except ValueError as error:
        raise OSError("recovery write escaped STORAGE") from error
    path.parent.mkdir(parents=True, exist_ok=True)
    cursor = path.parent
    while cursor != STORAGE.parent:
        if cursor.is_symlink():
            raise OSError("recovery configuration path contains a symlink")
        cursor = cursor.parent
    if path.is_symlink():
        raise OSError("recovery configuration path contains a symlink")
    temporary = path.with_name(path.name + f".tmp.{os.getpid()}")
    descriptor = os.open(
        temporary,
        os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_NOFOLLOW", 0),
        0o600,
    )
    try:
        with os.fdopen(descriptor, "w", encoding="ascii") as stream:
            stream.write(contents)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temporary, 0o600)
        os.replace(temporary, path)
        directory = os.open(path.parent, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass


def parse_marker(path: Path) -> str | None:
    if path.is_symlink() or not path.is_file():
        return None
    try:
        if path.stat().st_size > 128:
            return None
        lines = path.read_text(encoding="ascii").splitlines()
    except (OSError, UnicodeError):
        return None
    if len(lines) != 2 or lines[0] != MARKER_HEADER or not lines[1].startswith("request-id="):
        return None
    request_id = lines[1].split("=", 1)[1]
    return request_id if REQUEST_ID.fullmatch(request_id) else None


def sha256(path: Path) -> str | None:
    digest = hashlib.sha256()
    try:
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
    except OSError:
        return None
    return digest.hexdigest()


def valid_aircrack_overlay(state: Path) -> bool:
    module = STORAGE / AIRCRACK_RELATIVE
    sidecar = state / "aircrack.sha256"
    paths = (state, module, sidecar)
    if any(path.is_symlink() for path in paths) or not module.is_file():
        return False
    try:
        module.relative_to(STORAGE)
        sidecar.relative_to(STORAGE)
    except ValueError:
        return False
    for relative in (AIRCRACK_RELATIVE, STATE_RELATIVE / "aircrack.sha256"):
        cursor = STORAGE
        for part in relative.parts[:-1]:
            cursor /= part
            if cursor.is_symlink():
                return False
    if sidecar.parent != state or state != STORAGE / STATE_RELATIVE:
        return False
    try:
        expected = sidecar.read_text(encoding="ascii").strip()
    except OSError:
        return False
    return expected == AIRCRACK_SHA and sha256(module) == AIRCRACK_SHA


def run_quiet(command: list[str]) -> bool:
    try:
        result = subprocess.run(
            command,
            check=False,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            timeout=15,
        )
    except (OSError, subprocess.TimeoutExpired):
        return False
    return result.returncode == 0


def main() -> int:
    if not is_expected_mount(FLASH, "vfat", BOOT_UUID, MOUNTINFO, UUID_DIR):
        return 0
    if not is_expected_mount(STORAGE, "ext4", STORAGE_UUID, MOUNTINFO, UUID_DIR):
        return 0

    request_id = parse_marker(MARKER)
    if request_id is None:
        return 0

    done = STORAGE / DONE_RELATIVE
    try:
        if done.is_file() and not done.is_symlink() and \
                done.read_text(encoding="ascii").strip() == request_id:
            emit("offline-network-recovery result=already-applied")
            return 0
    except OSError:
        pass

    state = STORAGE / STATE_RELATIVE
    config = STORAGE / WIFI_PREFERENCE_RELATIVE
    try:
        atomic_write(config, "wifi-enabled=1\n")
        driver_rearmed = valid_aircrack_overlay(state)
        if driver_rearmed:
            atomic_write(state / "desired", "aircrack\n")
            for name in (
                "attempt", "healthy", "clean", "core-fail-count",
                "wifi-fail-count", "wifi-stable-since", "force-health-fail",
                "test-wifi-missing",
            ):
                candidate = state / name
                if candidate.is_file() and not candidate.is_symlink():
                    candidate.unlink()

        services_started = run_quiet([
            str(SYSTEMCTL), "start", "dbus.service", "connman.service", "sshd.service"
        ])
        wifi_enabled = run_quiet([str(CONNMANCTL), "enable", "wifi"])
        if not services_started or not wifi_enabled:
            emit(
                "offline-network-recovery result=retry-required "
                f"services={'started' if services_started else 'failed'} "
                f"radio={'enabled' if wifi_enabled else 'failed'}"
            )
            return 1

        atomic_write(done, request_id + "\n")
    except (OSError, ValueError) as error:
        emit(
            "offline-network-recovery result=failed "
            f"error={type(error).__name__}"
        )
        return 1

    emit(
        "offline-network-recovery result=applied wifi=enabled ssh=started "
        f"driver-rearmed={'yes' if driver_rearmed else 'no'} "
        "reboot-required=yes"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
