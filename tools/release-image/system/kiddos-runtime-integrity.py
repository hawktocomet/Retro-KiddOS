#!/usr/bin/env python3
"""Repair only checksum-verified, release-owned KiddOS runtime files."""

from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import sys
import tempfile
import time


LIVE_ROOT = Path(os.environ.get("KIDDOS_RUNTIME_ROOT", "/storage/roms"))
PACKAGE_ROOT = Path(os.environ.get(
    "KIDDOS_RUNTIME_PACKAGE", "/usr/share/kiddos-release/runtime/roms"
))
MANIFEST = Path(os.environ.get(
    "KIDDOS_RUNTIME_MANIFEST",
    "/usr/share/kiddos-release/runtime/runtime-inventory.json",
))
UPDATE_ROOT = Path(os.environ.get(
    "KIDDOS_RUNTIME_UPDATE_ROOT",
    str(LIVE_ROOT / ".kiddos-runtime-updates"),
))
UPDATE_MANIFEST = Path(os.environ.get(
    "KIDDOS_RUNTIME_UPDATE_MANIFEST",
    "/storage/.config/kiddos/runtime-overrides.json",
))
DIAGNOSTICS = Path(os.environ.get(
    "KIDDOS_BOOT_DIAGNOSTICS", "/usr/libexec/kiddos-boot-diagnostics"
))
SYSTEM_ROOT = Path(os.environ.get("KIDDOS_RUNTIME_SYSTEM_ROOT", "/"))
RUNTIME_ENV_FILE = Path(os.environ.get(
    "KIDDOS_RUNTIME_ENV_FILE", "/run/kiddos-runtime-overrides.env"
))

UPDATE_GENERATION_PATTERN = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$")
RUNTIME_UPDATE_PROTOCOL = "authorized-runtime-updates-v1"
VERIFIED_STAMP_VERSION = 1


def sha256(path: Path) -> str:
    with path.open("rb") as stream:
        if hasattr(hashlib, "file_digest"):
            return hashlib.file_digest(stream, "sha256").hexdigest()
        digest = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
        return digest.hexdigest()


def safe_relative(value: str) -> PurePosixPath:
    relative = PurePosixPath(value)
    if relative.is_absolute() or not relative.parts or ".." in relative.parts:
        raise ValueError(f"unsafe runtime inventory path: {value!r}")
    if any(part in {"", "."} for part in relative.parts):
        raise ValueError(f"unsafe runtime inventory path: {value!r}")
    if relative.as_posix() != value:
        raise ValueError(f"runtime inventory path is not canonical: {value!r}")
    return relative


def no_symlink_path(root: Path, relative: PurePosixPath) -> Path:
    current = root
    for part in relative.parts:
        current = current / part
        if current.is_symlink():
            raise ValueError(f"runtime path contains a symlink: {current}")
    return current


def require_no_symlink_components(path: Path) -> None:
    """Reject symlinks in every existing component of an absolute path."""
    absolute = path.absolute()
    current = Path(absolute.anchor)
    for part in absolute.parts[1:]:
        current = current / part
        try:
            mode = current.lstat().st_mode
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(mode):
            raise ValueError(f"runtime update path contains a symlink: {current}")


def require_private_storage_directory(path: Path) -> None:
    require_no_symlink_components(path)
    info = path.stat()
    if not stat.S_ISDIR(info.st_mode):
        raise ValueError("authorized update directory is not a directory")
    if info.st_mode & 0o077:
        raise ValueError("authorized update directory permissions are too broad")
    if os.geteuid() == 0 and info.st_uid != 0:
        raise ValueError("authorized update directory is not owned by root")


def matches(path: Path, entry: dict) -> bool:
    try:
        info = path.lstat()
        return (
            path.is_file()
            and not path.is_symlink()
            and info.st_size == entry["size"]
            and sha256(path) == entry["sha256"]
        )
    except (OSError, KeyError, TypeError):
        return False


def valid_record(entry: object) -> dict:
    if not isinstance(entry, dict):
        raise ValueError("runtime inventory entry is not an object")
    path = entry.get("path")
    digest = entry.get("sha256")
    size = entry.get("size")
    mode = entry.get("mode")
    if not isinstance(path, str):
        raise ValueError("runtime inventory path is not a string")
    safe_relative(path)
    if not isinstance(digest, str) or not re.fullmatch(r"[0-9a-f]{64}", digest):
        raise ValueError(f"invalid runtime checksum: {path}")
    if not isinstance(size, int) or isinstance(size, bool) or size < 0:
        raise ValueError(f"invalid runtime size: {path}")
    if not isinstance(mode, int) or isinstance(mode, bool) or mode not in (0o644, 0o755):
        raise ValueError(f"invalid runtime mode: {path}")
    return {"path": path, "sha256": digest, "size": size, "mode": mode}


def update_path_allowed(relative: PurePosixPath) -> bool:
    if relative.as_posix() == ".kiddos/kiddos-ui":
        return True
    return (
        len(relative.parts) == 2
        and relative.parts[0] == ".kiddos-ui-assets"
        and relative.suffix.lower() in {".png", ".svg", ".ttf", ".otf"}
    )


def read_update_manifest(manifest_path: Path) -> tuple[str, list[dict]]:
    """Validate one complete, checksum-valid developer update generation.

    The immutable SYSTEM package and manifest remain authoritative for the
    factory baseline. The private STORAGE manifest authorizes narrowly
    scoped UI overrides whose payloads are staged under GAMES before the
    manifest is atomically promoted.
    """
    manifest_path = manifest_path.absolute()
    if manifest_path.parent != UPDATE_MANIFEST.parent.absolute():
        raise ValueError("authorized update manifest is outside the private STORAGE directory")
    require_private_storage_directory(manifest_path.parent)
    require_no_symlink_components(manifest_path)
    info = manifest_path.lstat()
    if not stat.S_ISREG(info.st_mode):
        raise ValueError("authorized update manifest is not a regular file")
    if info.st_mode & 0o077:
        raise ValueError("authorized update manifest permissions are too broad")
    if os.geteuid() == 0 and info.st_uid != 0:
        raise ValueError("authorized update manifest is not owned by root")
    require_no_symlink_components(UPDATE_ROOT)
    document = json.loads(manifest_path.read_text(encoding="utf-8"))
    if not isinstance(document, dict) or document.get("version") != 1:
        raise ValueError("unsupported authorized update manifest")
    generation = document.get("generation")
    if not isinstance(generation, str) or not UPDATE_GENERATION_PATTERN.fullmatch(generation):
        raise ValueError("invalid authorized update generation")
    raw_entries = document.get("files")
    if not isinstance(raw_entries, list) or not raw_entries:
        raise ValueError("authorized update has no files")

    factory_document = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if factory_document.get("version") not in (1, 2) or not isinstance(
        factory_document.get("files"), list
    ):
        raise ValueError("factory runtime inventory unavailable for update policy")
    # UI development deployments may replace only the frontend executable and
    # its dedicated artwork/font asset directory. Hardware, emulator, Wi-Fi,
    # and game-progress runtimes remain factory-owned.
    for entry in factory_document["files"]:
        valid_record(entry)

    entries = []
    seen = set()
    generation_root = no_symlink_path(UPDATE_ROOT, PurePosixPath(generation))
    for raw_entry in raw_entries:
        entry = valid_record(raw_entry)
        relative = safe_relative(entry["path"])
        if not update_path_allowed(relative):
            raise ValueError(f"runtime path is not updateable: {relative}")
        if entry["path"] in seen:
            raise ValueError(f"duplicate authorized update path: {entry['path']}")
        seen.add(entry["path"])
        source = no_symlink_path(generation_root, relative)
        if not matches(source, entry):
            raise ValueError(
                f"authorized update payload failed checksum: {relative}"
            )
        entries.append(entry)
    return generation, entries


def load_authorized_updates() -> tuple[str, list[dict]]:
    try:
        return read_update_manifest(UPDATE_MANIFEST)
    except FileNotFoundError:
        return "", []
    except (OSError, ValueError, KeyError, TypeError,
            json.JSONDecodeError) as error:
        print(f"ignoring invalid authorized runtime update: {error}",
              file=sys.stderr)
        event("runtime-integrity update=ignored")
        return "", []


def event(message: str) -> None:
    try:
        import subprocess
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


def repair(entry: dict, package_root: Path) -> None:
    relative = safe_relative(entry["path"])
    source = no_symlink_path(package_root, relative)
    target = no_symlink_path(LIVE_ROOT, relative)
    if not matches(source, entry):
        raise ValueError(f"packaged runtime checksum mismatch: {relative}")
    if matches(target, entry):
        return

    target.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=".kiddos-runtime-", dir=target.parent
    )
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as output, source.open("rb") as input_stream:
            shutil.copyfileobj(input_stream, output, 1024 * 1024)
            output.flush()
            os.fsync(output.fileno())
        os.chmod(temporary, entry["mode"])
        with temporary.open("rb") as output:
            os.fsync(output.fileno())
        os.replace(temporary, target)
        directory_fd = os.open(target.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(directory_fd)
        finally:
            os.close(directory_fd)
        if not matches(target, entry):
            raise OSError(f"runtime repair did not validate: {relative}")
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass


def fsync_directory(path: Path) -> None:
    directory_fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(directory_fd)
    finally:
        os.close(directory_fd)


def atomic_write(path: Path, payload: bytes, mode: int = 0o600) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    require_private_storage_directory(path.parent)
    require_no_symlink_components(path)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=f".{path.name}.", dir=path.parent
    )
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as output:
            output.write(payload)
            output.flush()
            os.fsync(output.fileno())
        os.chmod(temporary, mode)
        with temporary.open("rb") as output:
            os.fsync(output.fileno())
        os.replace(temporary, path)
        fsync_directory(path.parent)
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass


def activate_update(candidate_manifest: Path) -> int:
    candidate_manifest = candidate_manifest.absolute()
    if candidate_manifest.parent != UPDATE_MANIFEST.parent.absolute() or not (
        candidate_manifest.name.startswith(f"{UPDATE_MANIFEST.name}.new-")
    ):
        raise ValueError("candidate update manifest is outside the authorized directory")
    generation, _ = read_update_manifest(candidate_manifest)
    candidate_bytes = candidate_manifest.read_bytes()
    backup_state = "ABSENT"
    if UPDATE_MANIFEST.exists() or UPDATE_MANIFEST.is_symlink():
        if UPDATE_MANIFEST.is_symlink() or not UPDATE_MANIFEST.is_file():
            raise ValueError("active update manifest is not a regular file")
        read_update_manifest(UPDATE_MANIFEST)
        backup = UPDATE_MANIFEST.with_name(
            f"{UPDATE_MANIFEST.name}.rollback-{generation}"
        )
        if backup.exists() or backup.is_symlink():
            raise ValueError(f"update rollback path already exists: {backup}")
        atomic_write(backup, UPDATE_MANIFEST.read_bytes())
        backup_state = str(backup)
    atomic_write(UPDATE_MANIFEST, candidate_bytes)
    print(f"ACTIVE_UPDATE_BACKUP={backup_state}")
    print(f"ACTIVE_UPDATE_GENERATION={generation}")
    return 0


def rollback_update(backup_state: str) -> int:
    require_private_storage_directory(UPDATE_MANIFEST.parent)
    if backup_state == "ABSENT":
        try:
            UPDATE_MANIFEST.unlink()
        except FileNotFoundError:
            pass
        fsync_directory(UPDATE_MANIFEST.parent)
        print("ACTIVE_UPDATE_ROLLED_BACK=ABSENT")
        return 0

    backup = Path(backup_state)
    backup = backup.absolute()
    expected_parent = UPDATE_MANIFEST.parent.absolute()
    if backup.parent != expected_parent or not backup.name.startswith(
        f"{UPDATE_MANIFEST.name}.rollback-"
    ):
        raise ValueError("rollback manifest is outside the authorized directory")
    require_no_symlink_components(backup)
    if not stat.S_ISREG(backup.lstat().st_mode):
        raise ValueError("rollback manifest is missing or invalid")
    read_update_manifest(backup)
    atomic_write(UPDATE_MANIFEST, backup.read_bytes())
    print(f"ACTIVE_UPDATE_ROLLED_BACK={backup}")
    return 0


def manifest_stamp() -> str:
    digest = hashlib.sha256()
    digest.update(MANIFEST.read_bytes())
    if UPDATE_MANIFEST.is_file():
        digest.update(UPDATE_MANIFEST.read_bytes())
    return digest.hexdigest()


def file_identity(path: Path, expected_size: int) -> dict | None:
    """Return metadata used to invalidate a prior checksum verification."""
    try:
        info = path.lstat()
    except OSError:
        return None
    if not stat.S_ISREG(info.st_mode) or info.st_size != expected_size:
        return None
    return {
        "size": info.st_size,
        "mtime_ns": info.st_mtime_ns,
        "ctime_ns": info.st_ctime_ns,
        "device": info.st_dev,
        "inode": info.st_ino,
    }


def stamp_matches(stamp_path: Path, expected_stamp: str,
                  effective: list[tuple[dict, Path | None]]) -> bool:
    """Trust a prior full SHA-256 pass only while each file identity is unchanged."""
    try:
        require_private_storage_directory(stamp_path.parent)
        stamp_info = stamp_path.lstat()
        if not stat.S_ISREG(stamp_info.st_mode) or stamp_info.st_mode & 0o077:
            return False
        if os.geteuid() == 0 and stamp_info.st_uid != 0:
            return False
        document = json.loads(stamp_path.read_text(encoding="utf-8"))
        if (not isinstance(document, dict) or
                document.get("version") != VERIFIED_STAMP_VERSION or
                document.get("manifest") != expected_stamp or
                not isinstance(document.get("files"), dict)):
            return False
        expected_paths = {entry["path"] for entry, _ in effective}
        if set(document["files"]) != expected_paths:
            return False
        for entry, _ in effective:
            relative = safe_relative(entry["path"])
            target = no_symlink_path(LIVE_ROOT, relative)
            identity = file_identity(target, entry["size"])
            if identity is None or document["files"].get(entry["path"]) != identity:
                return False
        return True
    except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError):
        return False


def verify_runtime() -> int:
    try:
        first_document = json.loads(MANIFEST.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        event(f"runtime-integrity result=failed error={type(error).__name__}")
        print(f"runtime integrity failed: {error}", file=sys.stderr)
        return 1
    if isinstance(first_document, dict) and first_document.get("version") == 2:
        return verify_system_runtime(first_document)

    total_started = time.perf_counter_ns()
    phase_started = total_started
    try:
        document = json.loads(MANIFEST.read_text(encoding="utf-8"))
        raw_entries = document["files"]
        if document.get("version") != 1 or not isinstance(raw_entries, list) or not raw_entries:
            raise ValueError("unsupported or empty runtime inventory")
        seen = set()
        entries = []
        for raw_entry in raw_entries:
            entry = valid_record(raw_entry)
            path = entry["path"]
            if path in seen:
                raise ValueError(f"duplicate runtime inventory path: {path}")
            seen.add(path)
            entries.append(entry)
        inventory_ms = (time.perf_counter_ns() - phase_started) // 1_000_000

        phase_started = time.perf_counter_ns()
        generation, update_entries = load_authorized_updates()
        update_root = UPDATE_ROOT / generation if generation else None
        updates_by_path = {entry["path"]: entry for entry in update_entries}
        effective = []
        for entry in entries:
            replacement = updates_by_path.pop(entry["path"], None)
            effective.append((replacement or entry,
                              update_root if replacement else PACKAGE_ROOT))
        for entry in updates_by_path.values():
            effective.append((entry, update_root))
        overrides_ms = (time.perf_counter_ns() - phase_started) // 1_000_000

        stamp_path = UPDATE_MANIFEST.parent / ".runtime-verified-stamp"
        expected_stamp = manifest_stamp()
        phase_started = time.perf_counter_ns()
        fast_verified = stamp_matches(stamp_path, expected_stamp, effective)
        cache_ms = (time.perf_counter_ns() - phase_started) // 1_000_000
        if fast_verified:
            event(
                f"runtime-integrity result=verified-fast recovered=0 "
                f"authorized-updates={len(update_entries)}"
            )
            print(
                f"fast-verified {len(entries)} factory runtime files; "
                f"authorized updates {len(update_entries)}"
            )
            print(
                "runtime-integrity profile_ms "
                f"total={(time.perf_counter_ns() - total_started) // 1_000_000} "
                f"inventory={inventory_ms} overrides={overrides_ms} cache={cache_ms}"
            )
            return 0

        phase_started = time.perf_counter_ns()
        for entry in entries:
            packaged = no_symlink_path(PACKAGE_ROOT, safe_relative(entry["path"]))
            if not matches(packaged, entry):
                raise ValueError(f"packaged runtime checksum mismatch: {entry['path']}")
        package_ms = (time.perf_counter_ns() - phase_started) // 1_000_000

        phase_started = time.perf_counter_ns()
        recovered = 0
        for entry, package_root in effective:
            relative = safe_relative(entry["path"])
            target = no_symlink_path(LIVE_ROOT, relative)
            if not matches(target, entry):
                assert package_root is not None
                repair(entry, package_root)
                recovered += 1
        verify_repair_ms = (time.perf_counter_ns() - phase_started) // 1_000_000
        phase_started = time.perf_counter_ns()
        if stamp_path.parent.is_dir() and (stamp_path.parent.lstat().st_mode & 0o077) == 0:
            identities = {}
            for entry, _ in effective:
                target = no_symlink_path(LIVE_ROOT, safe_relative(entry["path"]))
                identity = file_identity(target, entry["size"])
                if identity is None:
                    raise ValueError(f"runtime file changed after verification: {entry['path']}")
                identities[entry["path"]] = identity
            stamp_document = {
                "version": VERIFIED_STAMP_VERSION,
                "manifest": expected_stamp,
                "files": identities,
            }
            atomic_write(
                stamp_path,
                (json.dumps(stamp_document, sort_keys=True, separators=(",", ":")) + "\n")
                .encode("ascii"),
                0o600,
            )
        stamp_ms = (time.perf_counter_ns() - phase_started) // 1_000_000
        event(
            f"runtime-integrity result=verified recovered={recovered} "
            f"authorized-updates={len(update_entries)}"
        )
        print(
            f"verified {len(entries)} factory runtime files; "
            f"authorized updates {len(update_entries)}; recovered {recovered}"
        )
        print(
            "runtime-integrity profile_ms "
            f"total={(time.perf_counter_ns() - total_started) // 1_000_000} "
            f"inventory={inventory_ms} overrides={overrides_ms} cache={cache_ms} "
            f"package={package_ms} verify_repair={verify_repair_ms} stamp={stamp_ms}"
        )
        return 0
    except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError) as error:
        event(f"runtime-integrity result=failed error={type(error).__name__}")
        print(f"runtime integrity failed: {error}", file=sys.stderr)
        return 1


def system_record(raw_entry: object) -> dict:
    entry = valid_record(raw_entry)
    system_path = raw_entry.get("system_path") if isinstance(raw_entry, dict) else None
    if not isinstance(system_path, str):
        raise ValueError("SYSTEM runtime inventory entry has no system path")
    safe_relative(system_path)
    entry["system_path"] = system_path
    return entry


def matches_system(path: Path, entry: dict) -> bool:
    try:
        info = path.lstat()
        return (
            stat.S_ISREG(info.st_mode)
            and not path.is_symlink()
            and info.st_size == entry["size"]
            and stat.S_IMODE(info.st_mode) == entry["mode"]
            and sha256(path) == entry["sha256"]
        )
    except (OSError, KeyError, TypeError):
        return False


def write_runtime_environment(generation: str, updates: list[dict]) -> None:
    ui_override = next((entry for entry in updates
                        if entry["path"] == ".kiddos/kiddos-ui"), None)
    asset_override = any(entry["path"].startswith(".kiddos-ui-assets/")
                         for entry in updates)
    values = []
    if generation and ui_override:
        values.append(
            "KIDDOS_UI_EXECUTABLE_OVERRIDE="
            f"{UPDATE_ROOT / generation / '.kiddos/kiddos-ui'}"
        )
    if generation and asset_override:
        values.append(
            "KIDDOS_UI_ASSET_OVERRIDE_DIR="
            f"{UPDATE_ROOT / generation / '.kiddos-ui-assets'}"
        )
    if not values:
        try:
            RUNTIME_ENV_FILE.unlink()
        except FileNotFoundError:
            pass
        return

    RUNTIME_ENV_FILE.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=f".{RUNTIME_ENV_FILE.name}.", dir=RUNTIME_ENV_FILE.parent
    )
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "w", encoding="ascii") as output:
            output.write("\n".join(values) + "\n")
            output.flush()
            os.fsync(output.fileno())
        os.chmod(temporary, 0o600)
        os.replace(temporary, RUNTIME_ENV_FILE)
        fsync_directory(RUNTIME_ENV_FILE.parent)
    finally:
        temporary.unlink(missing_ok=True)


def verify_system_runtime(document: dict) -> int:
    """Verify immutable SYSTEM files and only explicitly authorized GAMES overrides."""
    started = time.perf_counter_ns()
    try:
        raw_entries = document.get("files")
        if not isinstance(raw_entries, list) or not raw_entries:
            raise ValueError("unsupported or empty SYSTEM runtime inventory")
        entries = [system_record(item) for item in raw_entries]
        logical_paths = [entry["path"] for entry in entries]
        system_paths = [entry["system_path"] for entry in entries]
        if len(set(logical_paths)) != len(logical_paths) or len(set(system_paths)) != len(system_paths):
            raise ValueError("duplicate SYSTEM runtime inventory path")

        for entry in entries:
            relative = safe_relative(entry["system_path"])
            target = no_symlink_path(SYSTEM_ROOT, relative)
            if not matches_system(target, entry):
                raise ValueError(
                    f"SYSTEM runtime dependency failed integrity validation: {entry['system_path']}"
                )

        generation, update_entries = load_authorized_updates()
        write_runtime_environment(generation, update_entries)
        elapsed = (time.perf_counter_ns() - started) // 1_000_000
        event(
            f"runtime-integrity result=system-verified files={len(entries)} "
            f"authorized-updates={len(update_entries)}"
        )
        print(
            f"verified {len(entries)} immutable SYSTEM runtime files; "
            f"authorized updates {len(update_entries)}"
        )
        print(f"runtime-integrity profile_ms total={elapsed}")
        return 0
    except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError) as error:
        try:
            RUNTIME_ENV_FILE.unlink()
        except OSError:
            pass
        event(f"runtime-integrity result=failed error={type(error).__name__}")
        print(f"runtime integrity failed: {error}", file=sys.stderr)
        return 1


def main() -> int:
    try:
        if len(sys.argv) == 1:
            return verify_runtime()
        if len(sys.argv) == 2 and sys.argv[1] == "--features":
            print(RUNTIME_UPDATE_PROTOCOL)
            return 0
        if len(sys.argv) == 3 and sys.argv[1] == "--validate-update":
            generation, entries = read_update_manifest(Path(sys.argv[2]))
            print(f"VALID_UPDATE_GENERATION={generation}")
            print(f"VALID_UPDATE_FILES={len(entries)}")
            return 0
        if len(sys.argv) == 3 and sys.argv[1] == "--activate-update":
            return activate_update(Path(sys.argv[2]))
        if len(sys.argv) == 3 and sys.argv[1] == "--rollback-update":
            return rollback_update(sys.argv[2])
        print(
            "usage: kiddos-runtime-integrity "
            "[--features | --validate-update CANDIDATE | "
            "--activate-update CANDIDATE | --rollback-update BACKUP|ABSENT]",
            file=sys.stderr,
        )
        return 2
    except (OSError, ValueError, KeyError, TypeError,
            json.JSONDecodeError) as error:
        print(f"runtime update transaction failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
