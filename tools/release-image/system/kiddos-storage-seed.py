#!/usr/bin/env python3
"""Build and apply the checked KiddOS first-boot STORAGE inventory."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import subprocess
import sys
import tempfile
import time


INVENTORY_NAME = "runtime-inventory.json"
SEED_VERSION = "2"
ASSET_NAMES = {
    "slots.conf": "slots",
    "experience.conf": "experience",
    "wifi-enabled.conf": "wifi",
    "audio.conf": "audio",
}
EXACT_STORAGE_FILES = {
    ".config/kiddos-early-start.sh",
    ".config/kiddos/mpv-input.conf",
    ".config/kiddos/alsa-output.conf",
    ".config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf",
    "roms/.kiddos/kiddos-ui",
    "roms/.kiddos/retropixel-server",
    "roms/.kiddos/wifi_helper.py",
    "cores/gambatte_libretro.so",
}


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def policy_for(root_name: str, relative: str) -> str:
    if root_name == "storage":
        name = PurePosixPath(relative).name
        if relative.startswith(".config/kiddos/") and name in ASSET_NAMES:
            return ASSET_NAMES[name]
        if relative in EXACT_STORAGE_FILES or relative.startswith("roms/.kiddos-ui-assets/"):
            return "exact"
        if relative.startswith(".config/rpp-wireless-persist/"):
            return "preserve"
        if relative.startswith("joypads/"):
            return "profile"
        return "preserve"
    if root_name == "persistent" and relative == "desired":
        return "wireless-desired"
    return "exact"


def build_inventory(payload: Path, wireless: Path) -> Path:
    payload = payload.resolve()
    wireless = wireless.resolve()
    roots = {
        "storage": payload / "storage",
        "wireless": wireless,
        "persistent": payload / "rpp-wireless-persist",
    }
    entries = []
    destinations = set()
    for root_name, source_root in roots.items():
        if not source_root.is_dir():
            raise ValueError(f"missing seed source directory: {source_root}")
        for source in sorted(source_root.rglob("*")):
            if source.is_dir():
                continue
            info = source.lstat()
            if not stat.S_ISREG(info.st_mode):
                raise ValueError(f"seed source is not a regular file: {source}")
            relative = source.relative_to(source_root).as_posix()
            prefix = ".config/rpp-wireless-persist/" if root_name in {"wireless", "persistent"} else ""
            target = prefix + relative
            if target in destinations:
                raise ValueError(f"duplicate seed destination: {target}")
            destinations.add(target)
            entries.append({
                "root": root_name,
                "source": relative,
                "target": target,
                "policy": policy_for(root_name, relative),
                "sha256": sha256_file(source),
                "size": info.st_size,
                "mode": stat.S_IMODE(info.st_mode),
            })
    entries.sort(key=lambda item: item["target"])
    document = {"version": 1, "files": entries}
    output = payload / INVENTORY_NAME
    output.write_text(json.dumps(document, sort_keys=True, separators=(",", ":")) + "\n")
    output.chmod(0o644)
    return output


def cpp_tokens(contents: str) -> list[str] | None:
    """Tokenize the whitespace and std::quoted subset used by LibraryData."""
    tokens: list[str] = []
    index = 0
    while index < len(contents):
        while index < len(contents) and contents[index].isspace():
            index += 1
        if index >= len(contents):
            break
        if contents[index] != '"':
            end = index
            while end < len(contents) and not contents[end].isspace():
                end += 1
            tokens.append(contents[index:end])
            index = end
            continue
        index += 1
        value = []
        while index < len(contents) and contents[index] != '"':
            if contents[index] == "\\":
                index += 1
                if index >= len(contents):
                    return None
            value.append(contents[index])
            index += 1
        if index >= len(contents):
            return None
        index += 1
        tokens.append("\0" + "".join(value))
        if index < len(contents) and not contents[index].isspace():
            return None
    return tokens


def valid_reference(value: str) -> bool:
    if not value or value.startswith("/"):
        return False
    parts = value.split("/")
    return all(part not in {"", ".", ".."} for part in parts)


def valid_slots(path: Path) -> bool:
    try:
        contents = path.read_text(encoding="utf-8")
    except (OSError, UnicodeError):
        return False
    lines = contents.splitlines()
    if len(lines) != 17 or lines[0] != "KIDDOS_SLOTS_V1":
        return False
    tokens = cpp_tokens("\n".join(lines[1:]))
    if tokens is None or len(tokens) != 16:
        return False
    for token in tokens:
        if not token.startswith("\0"):
            return False
        value = token[1:]
        if value and not valid_reference(value):
            return False
    return True


def valid_experience(path: Path) -> bool:
    try:
        tokens = cpp_tokens(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError):
        return False
    if not tokens or tokens[0] not in {
        "KIDDOS_EXPERIENCE_V1", "KIDDOS_EXPERIENCE_V2",
        "KIDDOS_EXPERIENCE_V3", "KIDDOS_EXPERIENCE_V4",
        "KIDDOS_EXPERIENCE_V5",
    }:
        return False
    version = tokens[0]
    cursor = 1

    def integer_token(position: int, maximum: int) -> tuple[int, int] | None:
        if position >= len(tokens) or not re.fullmatch(r"[0-9]+", tokens[position]):
            return None
        number = int(tokens[position])
        if number > maximum:
            return None
        return number, position + 1

    for _ in range(4):
        if cursor >= len(tokens) or tokens[cursor] not in {"D", "C"}:
            return False
        cursor += 1
        parsed = integer_token(cursor, 4096)
        if parsed is None:
            return False
        count, cursor = parsed
        order = []
        for _ in range(count):
            if cursor >= len(tokens) or not tokens[cursor].startswith("\0"):
                return False
            value = tokens[cursor][1:]
            cursor += 1
            if not valid_reference(value) or value in order:
                return False
            order.append(value)
        if version == "KIDDOS_EXPERIENCE_V3":
            parsed = integer_token(cursor, 4096)
            if parsed is None:
                return False
            approved_count, cursor = parsed
            approved = []
            for _ in range(approved_count):
                if cursor >= len(tokens) or not tokens[cursor].startswith("\0"):
                    return False
                value = tokens[cursor][1:]
                cursor += 1
                if not valid_reference(value) or value in approved:
                    return False
                approved.append(value)
            if cursor >= len(tokens) or tokens[cursor] not in {"A", "M"}:
                return False
            cursor += 1
            if any(value not in approved for value in order):
                return False
    if version != "KIDDOS_EXPERIENCE_V1":
        if cursor >= len(tokens) or tokens[cursor] not in {"0", "1"}:
            return False
        cursor += 1
        if version != "KIDDOS_EXPERIENCE_V5":
            if cursor >= len(tokens) or tokens[cursor] not in {"0", "1"}:
                return False
            cursor += 1
    return cursor == len(tokens)


def valid_wifi(path: Path) -> bool:
    try:
        return path.read_text(encoding="ascii") in {"wifi-enabled=0\n", "wifi-enabled=1\n"}
    except (OSError, UnicodeError):
        return False


def valid_audio(path: Path) -> bool:
    try:
        lines = path.read_text(encoding="ascii").splitlines()
    except (OSError, UnicodeError):
        return False
    values = {}
    for line in lines:
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        if key in {"volume", "maximum"}:
            if not re.fullmatch(r"[+-]?[0-9]+", value):
                return False
            values[key] = int(value)
        elif key == "muted":
            if value not in {"true", "false", "1", "0"}:
                return False
            values[key] = value
    return all(key in values for key in ("volume", "maximum", "muted"))


def valid_wireless_desired(path: Path) -> bool:
    try:
        return path.read_text(encoding="ascii") in {"aircrack\n", "stock\n"}
    except (OSError, UnicodeError):
        return False


def valid_gamepad(path: Path) -> bool:
    try:
        contents = path.read_text(encoding="utf-8")
    except (OSError, UnicodeError):
        return False
    return ('input_r2_btn = "nul"' in contents.splitlines() and
            'input_toggle_fast_forward_btn = "nul"' in contents.splitlines())


SETTING_VALIDATORS = {
    "slots": valid_slots,
    "experience": valid_experience,
    "wifi": valid_wifi,
    "audio": valid_audio,
    "wireless-desired": valid_wireless_desired,
}


def regular_non_symlink(path: Path) -> bool:
    try:
        return stat.S_ISREG(path.lstat().st_mode)
    except OSError:
        return False


def entry_source(roots: dict[str, Path], entry: dict) -> Path:
    relative = PurePosixPath(entry["source"])
    if relative.is_absolute() or ".." in relative.parts:
        raise ValueError(f"unsafe inventory path: {entry['source']}")
    return roots[entry["root"]].joinpath(*relative.parts)


def entry_target(storage: Path, entry: dict) -> Path:
    relative = PurePosixPath(entry["target"])
    if relative.is_absolute() or ".." in relative.parts:
        raise ValueError(f"unsafe target path: {entry['target']}")
    return storage.joinpath(*relative.parts)


def load_inventory(path: Path) -> tuple[dict, str]:
    raw = path.read_bytes()
    inventory = json.loads(raw)
    if inventory.get("version") != 1 or not isinstance(inventory.get("files"), list):
        raise ValueError("unsupported or malformed runtime inventory")
    return inventory, hashlib.sha256(raw).hexdigest()


def file_matches(path: Path, entry: dict) -> bool:
    if not regular_non_symlink(path):
        return False
    try:
        return path.stat().st_size == entry["size"] and sha256_file(path) == entry["sha256"]
    except OSError:
        return False


def target_valid(storage: Path, entry: dict) -> bool:
    target = entry_target(storage, entry)
    policy = entry["policy"]
    if policy in SETTING_VALIDATORS:
        return regular_non_symlink(target) and SETTING_VALIDATORS[policy](target)
    if policy == "exact":
        return file_matches(target, entry)
    if policy == "wireless-desired":
        return regular_non_symlink(target) and valid_wireless_desired(target)
    if policy == "profile":
        return regular_non_symlink(target) and valid_gamepad(target)
    return regular_non_symlink(target)


def marker_contents(inventory_hash: str) -> str:
    return f"seed-version={SEED_VERSION}\npayload-inventory-sha256={inventory_hash}\n"


def complete(storage: Path, marker: Path, entries: list[dict], inventory_hash: str) -> bool:
    if not regular_non_symlink(marker):
        return False
    try:
        if marker.read_text(encoding="ascii") != marker_contents(inventory_hash):
            return False
    except (OSError, UnicodeError):
        return False
    return all(target_valid(storage, entry) for entry in entries)


def fsync_directory(path: Path) -> None:
    descriptor = os.open(path, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def atomic_install(source: Path, target: Path, entry: dict) -> None:
    if not regular_non_symlink(source):
        raise OSError(f"required seed source is missing or not regular: {source}")
    target.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(prefix=f".{target.name}.kiddos-", dir=target.parent)
    temporary = Path(temporary_name)
    digest = hashlib.sha256()
    size = 0
    try:
        with os.fdopen(descriptor, "wb") as dst:
            with source.open("rb") as src:
                for block in iter(lambda: src.read(1024 * 1024), b""):
                    dst.write(block)
                    digest.update(block)
                    size += len(block)
            dst.flush()
            os.fchmod(dst.fileno(), entry["mode"])
            os.fsync(dst.fileno())
        if digest.hexdigest() != entry["sha256"] or size != entry["size"]:
            raise OSError(f"seed source failed inventory verification: {source}")
        os.replace(temporary, target)
        fsync_directory(target.parent)
    except Exception:
        try:
            temporary.unlink()
        except OSError:
            pass
        raise


def seed_entry(source: Path, target: Path, entry: dict) -> None:
    policy = entry["policy"]
    if policy in SETTING_VALIDATORS:
        if regular_non_symlink(target) and SETTING_VALIDATORS[policy](target):
            return
        atomic_install(source, target, entry)
        return
    if policy == "wireless-desired":
        if regular_non_symlink(target) and valid_wireless_desired(target):
            return
        atomic_install(source, target, entry)
        return
    if policy == "profile":
        if not regular_non_symlink(target):
            atomic_install(source, target, entry)
        return
    if policy == "exact":
        if file_matches(target, entry):
            return
        atomic_install(source, target, entry)
        return
    if not regular_non_symlink(target):
        atomic_install(source, target, entry)


def is_games_mounted(path: Path) -> bool:
    try:
        return subprocess.run([os.environ.get("KIDDOS_MOUNTPOINT", "mountpoint"), "-q", str(path)],
                              check=False, stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL).returncode == 0
    except OSError:
        return False


def seed() -> int:
    storage = Path(os.environ.get("KIDDOS_SEED_STORAGE", "/storage"))
    payload = Path(os.environ.get("KIDDOS_SEED_PAYLOAD", "/usr/share/kiddos-release/payload"))
    wireless = Path(os.environ.get("KIDDOS_SEED_WIRELESS", "/usr/share/kiddos-release/wireless"))
    helper = Path(os.environ.get("KIDDOS_SEED_GAMEPAD_HELPER", "/usr/libexec/kiddos-seed-gamepad-profile"))
    log_path = storage / ".config/kiddos/release-seed.log"
    marker = storage / ".config/kiddos/release-seed-complete"
    diagnostics = os.environ.get("KIDDOS_BOOT_DIAGNOSTICS", "/usr/libexec/kiddos-boot-diagnostics")

    def event(message: str) -> None:
        try:
            subprocess.run([diagnostics, "event", message], check=False,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           timeout=3, env=os.environ.copy())
        except (OSError, subprocess.SubprocessError):
            pass

    def log(message: str) -> None:
        with log_path.open("a", encoding="utf-8") as output:
            output.write(f"{time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())} {message}\n")
        event("storage-seed " + message)

    attempts = int(os.environ.get("KIDDOS_SEED_WAIT_ATTEMPTS", "1800"))
    delay = float(os.environ.get("KIDDOS_SEED_WAIT_SECONDS", "1"))
    games = storage / "roms"
    event("storage-seed waiting-for-resize-completion-and-games-mount")
    for _ in range(attempts):
        if not (storage / ".please_resize_me").exists() and is_games_mounted(games):
            break
        time.sleep(delay)
    else:
        print("timed out waiting for stock storage resize and GAMES mount", file=sys.stderr)
        event("storage-seed failed=resize-or-games-mount-timeout")
        return 1

    # Do not create /storage/.config before the vendor resize helper runs; it
    # treats that directory as evidence that STORAGE was already initialized.
    storage.mkdir(parents=True, exist_ok=True)
    log_path.parent.mkdir(parents=True, exist_ok=True)
    for relative in (
        ".config/kiddos", ".config/system.d", ".config/kiddos/retroarch",
        ".config/kiddos/retroarch/remaps/Gambatte", ".config/retroarch",
        ".config/rpp-wireless-persist", ".config/emulationstation/themes/rp-pocket/art/fonts",
        "roms/.kiddos", "roms/.kiddos-ui-assets", "cores", "joypads",
    ):
        (storage / relative).mkdir(parents=True, exist_ok=True)

    try:
        inventory, inventory_hash = load_inventory(payload / INVENTORY_NAME)
        roots = {
            "storage": payload / "storage",
            "wireless": wireless,
            "persistent": payload / "rpp-wireless-persist",
        }
        entries = inventory["files"]
        if complete(storage, marker, entries, inventory_hash):
            event("storage-seed runtime-inventory=already-verified")
            return 0
        try:
            marker.unlink()
            fsync_directory(marker.parent)
        except FileNotFoundError:
            pass
        log("storage resize complete; verifying and seeding runtime inventory")
        for entry in entries:
            seed_entry(entry_source(roots, entry), entry_target(storage, entry), entry)

        for profile in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
            subprocess.run([str(helper), str(payload / "storage/joypads" / profile),
                            str(storage / "joypads" / profile)], check=True)

        invalid = [entry["target"] for entry in entries if not target_valid(storage, entry)]
        if invalid:
            raise OSError("runtime inventory verification failed: " + ", ".join(invalid[:8]))

        expected_marker = marker_contents(inventory_hash).encode("ascii")
        marker.parent.mkdir(parents=True, exist_ok=True)
        descriptor, temporary_name = tempfile.mkstemp(prefix=".release-seed-complete-", dir=marker.parent)
        temporary = Path(temporary_name)
        try:
            with os.fdopen(descriptor, "wb") as output:
                output.write(expected_marker)
                output.flush()
                os.fchmod(output.fileno(), 0o600)
                os.fsync(output.fileno())
            os.replace(temporary, marker)
            fsync_directory(marker.parent)
        except Exception:
            try:
                temporary.unlink()
            except OSError:
                pass
            raise
        os.sync()
        log("runtime inventory verified and completion marker published")
        return 0
    except (OSError, ValueError, KeyError, json.JSONDecodeError, subprocess.CalledProcessError) as error:
        print(f"KiddOS STORAGE initialization failed: {error}", file=sys.stderr)
        log(f"seed=failed error={error}")
        return 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command")
    inventory_parser = subparsers.add_parser("inventory", help="write the build-time payload inventory")
    inventory_parser.add_argument("--payload", required=True, type=Path)
    inventory_parser.add_argument("--wireless", required=True, type=Path)
    args = parser.parse_args()
    if args.command == "inventory":
        try:
            output = build_inventory(args.payload, args.wireless)
        except (OSError, ValueError) as error:
            parser.exit(1, f"{error}\n")
        print(output)
        return 0
    return seed()


if __name__ == "__main__":
    raise SystemExit(main())
