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
import tempfile
import time


STORAGE = Path(os.environ.get("KIDDOS_DIAGNOSTICS_STORAGE", "/storage"))
LOG_DIR = Path(os.environ.get("KIDDOS_DIAGNOSTICS_DIR", STORAGE / ".kiddos-diagnostics"))
LOG_FILE = LOG_DIR / "factory-boot.log"
RUN_DIR = Path(os.environ.get("KIDDOS_DIAGNOSTICS_RUNTIME_DIR", "/run"))
BOOT_ID_FILE = Path(os.environ.get("KIDDOS_DIAGNOSTICS_BOOT_ID", "/proc/sys/kernel/random/boot_id"))
SYSTEMCTL = os.environ.get("KIDDOS_SYSTEMCTL", "/usr/bin/systemctl")
LOG_LIMIT = int(os.environ.get("KIDDOS_DIAGNOSTICS_MAX_BYTES", str(256 * 1024)))
ROTATIONS = 2
RUN_OUTPUT_LIMIT = 32 * 1024
MONITOR_WINDOW = 35 * 60
SECRET_VALUE = re.compile(
    r"(?i)\b(password|passphrase|psk|credential|secret|token)\b([\t ]*[:=][\t ]*)([^\s,;]+)"
)
CONTROL = re.compile(r"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]")


def storage_is_mounted() -> bool:
    if os.environ.get("KIDDOS_DIAGNOSTICS_REQUIRE_MOUNT", "1") != "1":
        return True
    return os.path.ismount(STORAGE)


def sanitize(value: str, limit: int = 1200) -> str:
    value = CONTROL.sub("?", value).replace("\r", " ").replace("\n", " ")
    value = SECRET_VALUE.sub(lambda match: match.group(1) + match.group(2) + "[REDACTED]", value)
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


def rotate_log(incoming_size: int) -> None:
    if not LOG_FILE.exists() or LOG_FILE.stat().st_size + incoming_size <= LOG_LIMIT:
        return
    oldest = LOG_FILE.with_name(LOG_FILE.name + f".{ROTATIONS}")
    try:
        oldest.unlink()
    except FileNotFoundError:
        pass
    for index in range(ROTATIONS - 1, 0, -1):
        source = LOG_FILE.with_name(LOG_FILE.name + f".{index}")
        if source.exists():
            os.replace(source, LOG_FILE.with_name(LOG_FILE.name + f".{index + 1}"))
    if LOG_FILE.exists():
        os.replace(LOG_FILE, LOG_FILE.with_name(LOG_FILE.name + ".1"))
    sync_directory(LOG_DIR)


def append_event(message: str, limit: int = 1200) -> bool:
    if not storage_is_mounted():
        return False
    LOG_DIR.mkdir(parents=True, exist_ok=True)
    os.chmod(LOG_DIR, 0o700)
    line = (
        f"{time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())} "
        f"boot={boot_id()} {sanitize(message, min(limit, LOG_LIMIT - 100))}\n"
    ).encode("utf-8", errors="replace")
    if len(line) > LOG_LIMIT:
        line = line[:LOG_LIMIT]
    lock_path = LOG_DIR / ".factory-boot.lock"
    with lock_path.open("a+b") as lock:
        os.fchmod(lock.fileno(), 0o600)
        fcntl.flock(lock.fileno(), fcntl.LOCK_EX)
        rotate_log(len(line))
        with LOG_FILE.open("ab") as output:
            os.fchmod(output.fileno(), 0o600)
            output.write(line)
            output.flush()
            os.fsync(output.fileno())
        sync_directory(LOG_DIR)
        fcntl.flock(lock.fileno(), fcntl.LOCK_UN)
    return True


def marker_phase() -> str:
    if (STORAGE / ".please_resize_me").exists():
        return "awaiting-resize"
    if not (STORAGE / ".configured").exists():
        return "stock-initialization-pending"
    if not (STORAGE / ".config/kiddos/release-seed-complete").exists():
        return "awaiting-runtime-seed"
    return "runtime-inventory-complete"


def run_systemctl(arguments: list[str]) -> str:
    try:
        result = subprocess.run(
            [SYSTEMCTL, *arguments], check=False, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, timeout=5, env=os.environ.copy(),
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        return f"unavailable:{type(error).__name__}"
    return sanitize(result.stdout, 9000).strip() or "none"


def snapshot() -> int:
    if not storage_is_mounted():
        return 0
    failed = run_systemctl(["--failed", "--no-legend", "--no-pager"])
    jobs = run_systemctl(["list-jobs", "--no-legend", "--no-pager"])
    units = (
        "fs-resize.service", "userconfig.service", "kiddos-storage-seed.service",
        "kiddos-hardware.service", "kiddos-wifi-policy.service", "kiddos-early.service",
        "kiddos-firstboot-identity.service", "kiddos-early-waiter.service",
        "kiddos-ui.service", "connman.service",
        "kernel-overlays.service", "systemd-modules-load.service", "storage.mount",
        "storage-roms.mount", "rpp-wireless-select.service",
        "rpp-wireless-consume.service", "rpp-wireless-health.service",
    )
    states = run_systemctl(["show", "--no-pager", "-p", "Id", "-p",
                            "ConditionResult", "-p",
                            "ActiveState", "-p",
                            "SubState", "-p", "Result", "-p", "NRestarts", "-p",
                            "ExecMainCode", "-p", "ExecMainStatus", *units])
    snapshot_text = (
        f"phase={marker_phase()} failed={failed} jobs={jobs} states={states}"
    )
    digest = hashlib.sha256(snapshot_text.encode("utf-8")).hexdigest()
    RUN_DIR.mkdir(parents=True, exist_ok=True)
    state_file = RUN_DIR / "kiddos-boot-diagnostics.snapshot"
    try:
        previous = state_file.read_text(encoding="ascii").strip()
    except OSError:
        previous = ""
    if digest != previous:
        append_event("systemd-snapshot " + snapshot_text, limit=14000)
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
    if not storage_is_mounted():
        return 1
    RUN_DIR.mkdir(parents=True, exist_ok=True)
    started_file = RUN_DIR / "kiddos-boot-diagnostics.started"
    started_file.write_text(f"{time.monotonic()}\n", encoding="ascii")
    os.chmod(started_file, 0o600)
    state_dir = STORAGE / ".config/rpp-wireless-persist"
    try:
        desired = (state_dir / "desired").read_text(encoding="ascii").strip()
        wireless = f"wireless-selection-armed:{desired}"
    except OSError:
        wireless = "wireless-selection-state=not-yet-provisioned"
    append_event(f"boot-start phase={marker_phase()} wireless={wireless}")
    return 0


def prepare_early_log(path: Path) -> int:
    if not storage_is_mounted():
        return 1
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists():
        descriptor = os.open(path, os.O_CREAT | os.O_APPEND | os.O_WRONLY, 0o600)
        os.fchmod(descriptor, 0o600)
        os.close(descriptor)
        return 0
    if path.stat().st_size <= 128 * 1024:
        os.chmod(path, 0o600)
        return 0
    with path.open("rb") as source:
        source.seek(-128 * 1024, os.SEEK_END)
        tail = source.read()
    first_line = tail.find(b"\n")
    if first_line >= 0:
        tail = tail[first_line + 1:]
    descriptor, temporary_name = tempfile.mkstemp(prefix=".kiddos-boot-log-", dir=path.parent)
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as output:
            output.write(tail)
            output.flush()
            os.fchmod(output.fileno(), 0o600)
            os.fsync(output.fileno())
        os.replace(temporary, path)
        sync_directory(path.parent)
    except Exception:
        try:
            temporary.unlink()
        except OSError:
            pass
        raise
    append_event("early-launcher-log bounded action=trimmed-to-128KiB")
    return 0


def capture_early_log(path: Path, previous_size: int) -> None:
    try:
        size = path.stat().st_size
        truncated = size < previous_size or size - previous_size > RUN_OUTPUT_LIMIT
        offset = previous_size if size >= previous_size and size - previous_size <= RUN_OUTPUT_LIMIT else max(0, size - RUN_OUTPUT_LIMIT)
        with path.open("rb") as source:
            source.seek(offset)
            data = source.read(RUN_OUTPUT_LIMIT)
    except OSError:
        return
    lines = data.decode("utf-8", errors="replace").splitlines()
    batch: list[str] = []
    batch_size = 0

    def flush() -> None:
        nonlocal batch, batch_size
        if batch:
            append_event("component=early-launcher process-output=" + "\n".join(batch), limit=3000)
            batch = []
            batch_size = 0

    for line in lines:
        safe_line = sanitize(line, 2400)
        if batch and batch_size + len(safe_line) > 2048:
            flush()
        batch.append(safe_line)
        batch_size += len(safe_line)
    flush()
    if truncated:
        append_event(f"component=early-launcher process-output=truncated limit={RUN_OUTPUT_LIMIT}")


def captured_run(component: str, command: list[str]) -> int:
    if not command:
        return 2
    early_log = STORAGE / ".config/kiddos-boot.log" if component == "early-launcher" else None
    previous_early_size = 0
    if early_log is not None:
        prepare_early_log(early_log)
        try:
            previous_early_size = early_log.stat().st_size
        except OSError:
            pass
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
    if early_log is not None:
        capture_early_log(early_log, previous_early_size)
        prepare_early_log(early_log)
    append_event(f"component={component} process=exited status={status}")
    return status


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("begin", help="record boot identity and initial phase")
    commands.add_parser("snapshot", help="record changed systemd failures, jobs and unit state")
    event_parser = commands.add_parser("event", help="record a bounded diagnostic event")
    event_parser.add_argument("message", nargs="+")
    log_parser = commands.add_parser("prepare-early-log", help="bound the early-launcher text log")
    log_parser.add_argument("path", type=Path)
    run_parser = commands.add_parser("run", help="capture a bounded child process output and status")
    run_parser.add_argument("component")
    run_parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()

    if args.action == "begin":
        return begin()
    if args.action == "snapshot":
        return snapshot()
    if args.action == "event":
        return 0 if append_event(" ".join(args.message)) else 1
    if args.action == "prepare-early-log":
        return prepare_early_log(args.path)
    command = args.command[1:] if args.command[:1] == ["--"] else args.command
    return captured_run(args.component, command)


if __name__ == "__main__":
    raise SystemExit(main())
