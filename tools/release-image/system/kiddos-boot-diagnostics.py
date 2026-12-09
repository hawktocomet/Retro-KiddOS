#!/usr/bin/env python3
"""Write bounded, credential-filtered factory boot diagnostics to STORAGE."""

from __future__ import annotations

import argparse
import fcntl
import hashlib
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time

from kiddos_mountinfo import describe_mount, is_expected_mount


STORAGE = Path(os.environ.get("KIDDOS_DIAGNOSTICS_STORAGE", "/storage"))
FLASH = Path(os.environ.get("KIDDOS_DIAGNOSTICS_FLASH", "/flash"))
STORAGE_UUID = os.environ.get(
    "KIDDOS_DIAGNOSTICS_STORAGE_UUID", "66a1cba6-bd6c-4d85-8545-c508246ae2ee"
)
STORAGE_LOG_DIR = Path(os.environ.get("KIDDOS_DIAGNOSTICS_DIR", STORAGE / ".kiddos-diagnostics"))
FLASH_LOG_DIR = FLASH / "KIDDOS-DIAGNOSTICS"
ACTIVE_LOG_DIR: Path | None = None
FLASH_RW = False
RUN_DIR = Path(os.environ.get("KIDDOS_DIAGNOSTICS_RUNTIME_DIR", "/run"))
BOOT_ID_FILE = Path(os.environ.get("KIDDOS_DIAGNOSTICS_BOOT_ID", "/proc/sys/kernel/random/boot_id"))
SYSTEMCTL = os.environ.get("KIDDOS_SYSTEMCTL", "/usr/bin/systemctl")
LOG_LIMIT = int(os.environ.get("KIDDOS_DIAGNOSTICS_MAX_BYTES", str(256 * 1024)))
ROTATIONS = 2
RUN_OUTPUT_LIMIT = 32 * 1024
MONITOR_WINDOW = 35 * 60
SECRET_VALUE = re.compile(
    r"(?i)\b(password|passphrase|psk|credential|secret|token|private[ _-]?key|"
    r"ssid|service[_ -]?id|service[_ -]?name|network[_ -]?name)\b"
    r"([\t ]*[:=][\t ]*)([^,\r\n]+)"
)
CONNMAN_SERVICE_ID = re.compile(r"(?i)\bwifi_[0-9a-f]{8,}_[a-z0-9_-]+\b")
CONTROL = re.compile(r"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]")


def storage_is_mounted() -> bool:
    """Reject initramfs tmpfs fallback; only the prebuilt ext4 volume is primary."""
    return is_expected_mount(STORAGE, "ext4", STORAGE_UUID)


def select_log_dir() -> Path | None:
    global ACTIVE_LOG_DIR, FLASH_RW
    if storage_is_mounted():
        ACTIVE_LOG_DIR = STORAGE_LOG_DIR
        return ACTIVE_LOG_DIR
    if not os.path.ismount(FLASH):
        ACTIVE_LOG_DIR = None
        return None
    try:
        result = subprocess.run(
            ["/usr/bin/mount", "-o", "remount,rw", str(FLASH)],
            check=False, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, timeout=3,
        )
    except (OSError, subprocess.TimeoutExpired):
        ACTIVE_LOG_DIR = None
        return None
    if result.returncode != 0:
        ACTIVE_LOG_DIR = None
        return None
    FLASH_RW = True
    ACTIVE_LOG_DIR = FLASH_LOG_DIR
    return ACTIVE_LOG_DIR


def restore_flash_read_only() -> None:
    global FLASH_RW
    if not FLASH_RW:
        return
    try:
        subprocess.run(
            ["/usr/bin/sync", "-f", str(FLASH_LOG_DIR)],
            check=False, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, timeout=3,
        )
        subprocess.run(
            ["/usr/bin/mount", "-o", "remount,ro", str(FLASH)],
            check=False, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, timeout=3,
        )
    except (OSError, subprocess.TimeoutExpired):
        pass
    FLASH_RW = False


def sanitize(value: str, limit: int = 1200) -> str:
    value = CONTROL.sub("?", value)
    value = SECRET_VALUE.sub(lambda match: match.group(1) + match.group(2) + "[REDACTED]", value)
    value = CONNMAN_SERVICE_ID.sub("wifi_[REDACTED]", value)
    value = value.replace("\r", " ").replace("\n", " ")
    return value[:limit]


def boot_id() -> str:
    try:
        value = BOOT_ID_FILE.read_text(encoding="ascii").strip()
    except OSError:
        value = "unavailable"
    return re.sub(r"[^A-Za-z0-9._-]", "?", value)[:80] or "unavailable"


def sync_directory(path: Path) -> None:
    descriptor = os.open(path, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def rotate_log(log_dir: Path, incoming_size: int) -> None:
    log_file = log_dir / "factory-boot.log"
    if not log_file.exists() or log_file.stat().st_size + incoming_size <= LOG_LIMIT:
        return
    oldest = log_file.with_name(log_file.name + f".{ROTATIONS}")
    try:
        oldest.unlink()
    except FileNotFoundError:
        pass
    for index in range(ROTATIONS - 1, 0, -1):
        source = log_file.with_name(log_file.name + f".{index}")
        if source.exists():
            os.replace(source, log_file.with_name(log_file.name + f".{index + 1}"))
    if log_file.exists():
        os.replace(log_file, log_file.with_name(log_file.name + ".1"))
    sync_directory(log_dir)


def append_event(message: str, limit: int = 1200) -> bool:
    log_dir = ACTIVE_LOG_DIR if ACTIVE_LOG_DIR is not None else select_log_dir()
    if log_dir is None:
        return False
    try:
        log_dir.mkdir(parents=True, exist_ok=True)
        os.chmod(log_dir, 0o700)
        line = (
            f"{time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())} "
            f"boot={boot_id()} {sanitize(message, min(limit, LOG_LIMIT - 100))}\n"
        ).encode("utf-8", errors="replace")
        if len(line) > LOG_LIMIT:
            line = line[:LOG_LIMIT]
        log_file = log_dir / "factory-boot.log"
        lock_path = log_dir / ".factory-boot.lock"
        with lock_path.open("a+b") as lock:
            os.fchmod(lock.fileno(), 0o600)
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX)
            rotate_log(log_dir, len(line))
            with log_file.open("ab") as output:
                os.fchmod(output.fileno(), 0o600)
                output.write(line)
                output.flush()
                os.fsync(output.fileno())
            sync_directory(log_dir)
            fcntl.flock(lock.fileno(), fcntl.LOCK_UN)
        return True
    except OSError:
        # Diagnostic storage is best effort; failure cannot gate KiddOS.
        return False


def startup_phase() -> str:
    if not storage_is_mounted():
        return "storage-unmounted"
    if (STORAGE / ".please_resize_me").exists():
        return "unexpected-resize-marker"
    if not (STORAGE / ".config/kiddos/wifi-enabled.conf").is_file():
        return "factory-config-incomplete"
    if not Path("/usr/share/kiddos-release/runtime/runtime-inventory.json").is_file():
        return "runtime-manifest-missing"
    return "prebuilt-runtime"


def run_systemctl(arguments: list[str]) -> str:
    try:
        result = subprocess.run(
            [SYSTEMCTL, *arguments], check=False, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, timeout=2, env=os.environ.copy(),
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        return f"unavailable:{type(error).__name__}"
    body = sanitize(result.stdout, 7000).strip() or "none"
    return f"exit={result.returncode}:{body}"


def run_findmnt() -> str:
    storage = sanitize(describe_mount(STORAGE), 300)
    games = sanitize(describe_mount(STORAGE / "roms"), 300)
    return f"storage={storage}; games={games}"


def wifi_interface_readiness() -> str:
    interface = Path("/sys/class/net/wlan0")
    if not interface.exists():
        return "wifi-driver=missing usb-adapter=unavailable rtl8188eu-firmware=" + (
            "present" if Path(
                "/usr/lib/kernel-overlays/base/lib/firmware/rtlwifi/rtl8188eufw.bin"
            ).is_file() else "missing"
        )

    driver = "unavailable"
    module = "unavailable"
    device = interface / "device"
    try:
        driver = (device / "driver").resolve(strict=True).name
    except OSError:
        pass
    try:
        module = (device / "driver/module").resolve(strict=True).name
    except OSError:
        pass

    usb = "not-usb"
    try:
        for parent in (device.resolve(strict=True), *device.resolve(strict=True).parents):
            vendor = parent / "idVendor"
            product = parent / "idProduct"
            if vendor.is_file() and product.is_file():
                usb = f"{vendor.read_text().strip()}:{product.read_text().strip()}"
                break
    except OSError:
        usb = "unavailable"

    firmware = "present" if Path(
        "/usr/lib/kernel-overlays/base/lib/firmware/rtlwifi/rtl8188eufw.bin"
    ).is_file() else "missing"
    return f"wifi-driver={driver} wifi-module={module} usb-adapter={usb} rtl8188eu-firmware={firmware}"


def connman_wifi_readiness() -> str:
    try:
        result = subprocess.run(
            ["/usr/bin/connmanctl", "technologies"], check=False,
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
            text=True, timeout=2, env=os.environ.copy(),
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        return f"connman-wifi=unavailable:{type(error).__name__}"
    if result.returncode != 0:
        return f"connman-wifi=command-failed:{result.returncode}"
    section = re.search(
        r"/net/connman/technology/wifi\s*(.*?)(?=\n/|\Z)",
        result.stdout, flags=re.DOTALL,
    )
    if not section:
        return "connman-wifi=technology-missing"
    values = section.group(1)
    powered = re.search(r"(?m)^\s*Powered\s*=\s*(True|False)\s*$", values)
    connected = re.search(r"(?m)^\s*Connected\s*=\s*(True|False)\s*$", values)
    return "connman-wifi=powered-{} connected-{}".format(
        powered.group(1).lower() if powered else "unknown",
        connected.group(1).lower() if connected else "unknown",
    )


def supplicant_bus_readiness() -> str:
    try:
        result = subprocess.run(
            ["/usr/bin/busctl", "--system", "--no-pager", "--no-legend", "list"],
            check=False, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
            text=True, timeout=2, env=os.environ.copy(),
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        return f"system-bus=unavailable:{type(error).__name__}"
    if result.returncode != 0:
        return f"system-bus=command-failed:{result.returncode}"
    owner = any(
        line.split(maxsplit=1)[:1] == ["fi.w1.wpa_supplicant1"]
        for line in result.stdout.splitlines()
    )
    socket_state = "present" if Path("/run/dbus/system_bus_socket").exists() else "missing"
    return f"system-bus-socket={socket_state} supplicant-dbus={'owned' if owner else 'not-owned'}"


def parent_wifi_preference() -> str:
    try:
        value = (STORAGE / ".config/kiddos/wifi-enabled.conf").read_text(
            encoding="ascii"
        ).strip()
    except OSError:
        return "parent-wifi-preference=unavailable"
    if value == "wifi-enabled=1":
        return "parent-wifi-preference=enabled"
    if value == "wifi-enabled=0":
        return "parent-wifi-preference=disabled"
    return "parent-wifi-preference=invalid"


def hardware_readiness() -> str:
    result = []
    for name in ("backlight", "drm", "input", "power_supply"):
        path = Path("/sys/class") / name
        try:
            devices = sorted(entry.name for entry in path.iterdir())
        except OSError:
            devices = []
        result.append(f"{name}={','.join(devices[:12]) or 'none'}")
    for name in ("dri", "fb"):
        path = Path("/dev") / name
        try:
            devices = sorted(entry.name for entry in path.iterdir())
        except OSError:
            devices = []
        result.append(f"dev-{name}={','.join(devices[:12]) or 'none'}")
    network = Path("/sys/class/net")
    try:
        interfaces = sorted(entry.name for entry in network.iterdir())
    except OSError:
        interfaces = []
    result.append(f"net={','.join(interfaces[:16]) or 'none'}")
    result.append(wifi_interface_readiness())
    result.append(connman_wifi_readiness())
    result.append(supplicant_bus_readiness())
    result.append(parent_wifi_preference())
    sound = Path("/dev/snd")
    try:
        nodes = sorted(entry.name for entry in sound.iterdir())
    except OSError:
        nodes = []
    result.append(f"dev-snd={','.join(nodes[:16]) or 'none'}")
    try:
        cards = Path("/proc/asound/cards").read_text(encoding="utf-8", errors="replace")
        result.append(f"asound-cards={sanitize(cards, 700).strip() or 'none'}")
    except OSError:
        result.append("asound-cards=unavailable")
    return ";".join(result)


def bounded_command(command: list[str], timeout: float, byte_limit: int) -> str:
    try:
        result = subprocess.run(
            command, check=False, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, timeout=timeout, env=os.environ.copy(),
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        return f"unavailable:{type(error).__name__}"
    value = sanitize(result.stdout, byte_limit)
    if len(result.stdout.encode("utf-8", errors="replace")) > byte_limit:
        value += " [truncated]"
    return value.strip() or "none"


def journal_tail() -> str:
    return bounded_command(
        ["/usr/bin/journalctl", "-b", "-n", "90", "--no-pager", "-o", "short-monotonic"],
        2, 12000,
    )


def early_log_tail() -> str:
    for candidate in (STORAGE / "init.log", Path("/dev/init.log")):
        try:
            if candidate.is_file():
                with candidate.open("rb") as source:
                    source.seek(max(0, candidate.stat().st_size - 12000))
                    return sanitize(source.read(12000).decode("utf-8", errors="replace"), 12000)
        except OSError:
            continue
    return "unavailable"


def kernel_tail() -> str:
    try:
        result = subprocess.run(
            ["/usr/bin/dmesg"], check=False, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, timeout=1.5, env=os.environ.copy(),
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        return f"unavailable:{type(error).__name__}"
    value = result.stdout
    byte_limit = 16000
    encoded_size = len(value.encode("utf-8", errors="replace"))
    if encoded_size > byte_limit:
        value = value[:5000] + "\n[early kernel log middle truncated]\n" + value[-10000:]
    value = sanitize(value, byte_limit)
    if encoded_size > byte_limit:
        value += " [truncated]"
    return value.strip() or "none"


def snapshot() -> int:
    select_log_dir()
    failed = run_systemctl(["--failed", "--no-legend", "--no-pager"])
    jobs = run_systemctl(["list-jobs", "--no-legend", "--no-pager"])
    units = (
        "kiddos.target", "kiddos-runtime-integrity.service",
        "kiddos-identity.service", "kiddos-hardware.service",
        "kiddos-home.service", "kiddos-splash.service",
        "kiddos-wifi-policy.service", "kiddos-storage-sync.service",
        "dbus.service", "connman.service", "wpa_supplicant.service",
        "sshd.service", "kernel-overlays.service",
        "network-base.service", "systemd-modules-load.service",
        "systemd-udevd.service", "systemd-udev-trigger.service", "storage.mount",
        "rpp-wireless-select.service", "rpp-wireless-consume.service",
        "rpp-wireless-health.service", "storage-roms.mount",
        "kiddos-journal-storage.service", "systemd-journal-flush.service",
    )
    states = run_systemctl(["show", "--no-pager", "-p", "Id", "-p",
                            "ConditionResult", "-p",
                            "ActiveState", "-p",
                            "SubState", "-p", "Result", "-p", "NRestarts", "-p",
                            "ExecMainCode", "-p", "ExecMainStatus", *units])
    snapshot_text = (
        f"phase={startup_phase()} failed={failed} jobs={jobs} states={states} "
        f"mounts={run_findmnt()} hardware={hardware_readiness()} "
        f"journal-tail={journal_tail()}"
    )
    digest = hashlib.sha256(snapshot_text.encode("utf-8")).hexdigest()
    RUN_DIR.mkdir(parents=True, exist_ok=True)
    state_file = RUN_DIR / "kiddos-boot-diagnostics.snapshot"
    try:
        previous = state_file.read_text(encoding="ascii").strip()
    except OSError:
        previous = ""
    recorded = digest == previous or append_event(
        "systemd-snapshot " + snapshot_text, limit=14000
    )
    if recorded:
        state_file.write_text(digest + "\n", encoding="ascii")
        os.chmod(state_file, 0o600)

    started_file = RUN_DIR / "kiddos-boot-diagnostics.started"
    try:
        started = float(started_file.read_text(encoding="ascii").strip())
    except (OSError, ValueError):
        started = time.monotonic()
        started_file.write_text(f"{started}\n", encoding="ascii")
        os.chmod(started_file, 0o600)
    if time.monotonic() - started >= MONITOR_WINDOW:
        append_event("systemd-monitor stopped reason=bounded-window-complete")
        try:
            subprocess.run([SYSTEMCTL, "--no-block", "stop", "kiddos-boot-diagnostics.timer"],
                           check=False, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=5)
        except (OSError, subprocess.TimeoutExpired):
            pass
    return 0


def begin() -> int:
    select_log_dir()
    RUN_DIR.mkdir(parents=True, exist_ok=True)
    started_file = RUN_DIR / "kiddos-boot-diagnostics.started"
    started_file.write_text(f"{time.monotonic()}\n", encoding="ascii")
    os.chmod(started_file, 0o600)
    state_dir = STORAGE / ".config/rpp-wireless-persist"
    try:
        desired = (state_dir / "desired").read_text(encoding="ascii").strip()
        wireless = f"wireless-selection-preprovisioned:{desired}"
    except OSError:
        wireless = "wireless-selection-state=not-yet-provisioned"
    append_event(
        f"boot-start phase={startup_phase()} wireless={wireless} "
        f"early-kernel={kernel_tail()} early-initramfs={early_log_tail()} "
        f"early-systemd-journal={journal_tail()}",
        limit=30000,
    )
    return 0


def captured_run(component: str, command: list[str]) -> int:
    if not command:
        return 2
    append_event(f"component={component} process=starting command={Path(command[0]).name}")
    try:
        child = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                 bufsize=0, env=os.environ.copy())
    except OSError as error:
        append_event(f"component={component} process=spawn-failed error={type(error).__name__}")
        return 127

    def forward_signal(signum: int, _frame: object) -> None:
        if child.poll() is None:
            try:
                child.send_signal(signum)
            except ProcessLookupError:
                pass

    previous_handlers = {}
    for signum in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        previous_handlers[signum] = signal.signal(signum, forward_signal)
    append_event(f"component={component} process=started pid={child.pid}")
    budget = RUN_OUTPUT_LIMIT
    buffer = bytearray()
    truncated = False
    output_batch: list[str] = []
    output_batch_size = 0

    def flush_output() -> None:
        nonlocal output_batch, output_batch_size
        if output_batch:
            append_event(f"component={component} process-output=" + "\n".join(output_batch),
                         limit=3000)
            output_batch = []
            output_batch_size = 0

    def record_chunk(chunk: bytes) -> None:
        nonlocal budget, truncated, output_batch_size
        if budget <= 0:
            if not truncated:
                append_event(f"component={component} process-output=truncated limit={RUN_OUTPUT_LIMIT}")
                truncated = True
            return
        chunk = chunk[:budget]
        budget -= len(chunk)
        decoded = chunk.decode("utf-8", errors="replace")
        for line in decoded.splitlines() or ([decoded] if decoded else []):
            safe_line = sanitize(line, 2400)
            if output_batch and output_batch_size + len(safe_line) > 2048:
                flush_output()
            output_batch.append(safe_line)
            output_batch_size += len(safe_line)
        if output_batch_size >= 2048:
            flush_output()

    try:
        assert child.stdout is not None
        while True:
            chunk = child.stdout.read(2048)
            if not chunk:
                break
            buffer.extend(chunk)
            while b"\n" in buffer:
                line, _, rest = buffer.partition(b"\n")
                buffer = bytearray(rest)
                record_chunk(bytes(line[:2048]))
            while len(buffer) > 4096:
                record_chunk(bytes(buffer[:2048]))
                del buffer[:2048]
        if buffer:
            record_chunk(bytes(buffer[:4096]))
        status = child.wait()
    finally:
        for signum, handler in previous_handlers.items():
            signal.signal(signum, handler)
    flush_output()
    if status < 0:
        status = 128 + -status
    append_event(f"component={component} process=exited status={status}")
    return status


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("begin", help="record boot identity and initial phase")
    commands.add_parser("snapshot", help="record changed systemd failures, jobs and unit state")
    event_parser = commands.add_parser("event", help="record a bounded diagnostic event")
    event_parser.add_argument("message", nargs="+")
    run_parser = commands.add_parser("run", help="capture a bounded child process output and status")
    run_parser.add_argument("component")
    run_parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()

    if args.action == "begin":
        result = begin()
    elif args.action == "snapshot":
        result = snapshot()
    elif args.action == "event":
        result = 0 if append_event(" ".join(args.message)) else 1
    else:
        command = args.command[1:] if args.command[:1] == ["--"] else args.command
        result = captured_run(args.component, command)
    restore_flash_read_only()
    return result


if __name__ == "__main__":
    raise SystemExit(main())
