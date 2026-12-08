"""Reconcile verified, explicitly owned files on registered card volumes."""
from contextlib import contextmanager
import ctypes
from dataclasses import dataclass
import errno
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import sys
from uuid import UUID, uuid4

from .catalog import WantedFile
from .errors import OperationCancelled
from .library import PLATFORMS, clean_name, digest

CONTROL = ".kiddos-media-manager"
MARKER = f"{CONTROL}/identity.json"
MANIFEST = f"{CONTROL}/manifest.json"
MAX_JSON = 8 * 1024 * 1024
CHUNK = 1024 * 1024
HEX_HASH = re.compile(r"[0-9a-f]{64}\Z")
JOURNAL = """CREATE TABLE IF NOT EXISTS sync_transaction (
    device TEXT PRIMARY KEY REFERENCES card(device), body TEXT NOT NULL
)"""
INTENTS = """CREATE TABLE IF NOT EXISTS sync_intent (
    tx TEXT NOT NULL, name TEXT NOT NULL, PRIMARY KEY(tx, name)
)"""

_AT_FDCWD = -100
_RENAME_NOREPLACE = 1
if sys.platform.startswith("linux"):
    _LIBC = ctypes.CDLL(None, use_errno=True)
    _RENAMEAT2 = getattr(_LIBC, "renameat2", None)
    if _RENAMEAT2 is not None:
        _RENAMEAT2.argtypes = [ctypes.c_int, ctypes.c_char_p,
                               ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
        _RENAMEAT2.restype = ctypes.c_int
else:
    _RENAMEAT2 = None


@dataclass(frozen=True)
class Volume:
    root: Path
    token: str
    label: str
    cluster: int = 32768
    device: Path | None = None
    binding: str | None = None


@dataclass(frozen=True)
class Plan:
    device: str
    token: str
    identity: str
    previous: dict
    wanted: dict
    changes: dict
    required: int
    available: int

    @property
    def additions(self):
        return [name for name, change in self.changes.items() if change["new"] is not None]

    @property
    def removals(self):
        return [name for name, change in self.changes.items() if change["new"] is None]

    @property
    def unchanged(self):
        return sorted(set(self.wanted) - set(self.changes))


def regular_file(path):
    if path is None:
        return False
    try:
        info = path.lstat()
    except FileNotFoundError:
        return False
    if not stat.S_ISREG(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x400:
        raise ValueError(f"Unsafe destination file: {path.name}")
    return True


def verify_directory(path):
    info = path.lstat()
    if not stat.S_ISDIR(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x400:
        raise ValueError(f"Unsafe destination directory: {path.name}")


def validated_content(name):
    path = PurePosixPath(name)
    parts = path.parts
    if (not parts or path.as_posix() != name or any(part != clean_name(part) and
            not (index == len(parts) - 1 and part == clean_name(path.stem) + path.suffix)
            for index, part in enumerate(parts))):
        raise ValueError(f"Unsafe content path: {name}")
    first = parts[0]
    allowed = False
    ext = path.suffix.lower()
    if first in PLATFORMS and len(parts) == 2:
        allowed = ext in PLATFORMS[first] | {".png"}
    elif first == "movies" and len(parts) == 2:
        allowed = ext in {".mp4", ".m4v", ".png"}
    elif first == "music" and len(parts) == 3:
        allowed = ext in {".m4a", ".mp3"} or parts[-1] == "cover.png" or parts[-1].endswith(
            (".mp3.cover.png", ".m4a.cover.png"))
    elif first == "tvshows":
        allowed = ((len(parts) == 3 and parts[-1] == "poster.png") or
                   (len(parts) == 4 and re.fullmatch(r"Season \d{2}", parts[2])
                    and ext in {".mp4", ".m4v"}))
    if not allowed:
        raise ValueError(f"Path is outside the permitted media layout: {name}")
    return parts


def permit_internal(relative):
    parts = relative.split("/")
    if not (relative in {MARKER, MANIFEST} or
            (len(parts) == 3 and parts[0] == CONTROL and re.fullmatch(r"[0-9a-f]{32}", parts[1])
             and re.fullmatch(r"(journal\.json|[0-9]+\.(new|old))", parts[2]))):
        raise ValueError("Invalid sync control path")
    return parts


def encode(value):
    payload = json.dumps(value, sort_keys=True, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    if len(payload) > MAX_JSON:
        raise ValueError("Sync metadata exceeds the supported size")
    return payload


def read_json(path):
    if not regular_file(path):
        return None
    with path.open("rb") as stream:
        content = stream.read(MAX_JSON + 1)
    if len(content) > MAX_JSON:
        raise ValueError("Oversized card metadata")
    try:
        value = json.loads(content)
    except (ValueError, UnicodeError) as error:
        raise ValueError(f"Unreadable card metadata: {path.name}") from error
    if not isinstance(value, dict):
        raise ValueError("Invalid card metadata")
    return value


def rename_new(source, target):
    if os.name == "nt":
        source.rename(target)  # Windows MoveFile refuses an existing destination.
    elif sys.platform.startswith("linux"):
        if _RENAMEAT2 is None:
            raise OSError(errno.ENOSYS, "Atomic no-overwrite renameat2 is unavailable", str(target))
        result = _RENAMEAT2(_AT_FDCWD, os.fsencode(source), _AT_FDCWD,
                            os.fsencode(target), _RENAME_NOREPLACE)
        if result:
            error = ctypes.get_errno() or errno.EIO
            raise OSError(error, os.strerror(error), str(target))
    else:
        # Preserve the previous no-overwrite behavior on other POSIX systems.
        os.link(source, target)
        source.unlink()


def write_json(path, value, replace=False):
    payload = encode(value)
    temporary = metadata_temporary(path)
    if regular_file(temporary):
        temporary.unlink()
    created = False
    try:
        with temporary.open("xb") as stream:
            created = True
            stream.write(payload)
            stream.flush()
            os.fsync(stream.fileno())
        if replace:
            temporary.replace(path)
        else:
            rename_new(temporary, path)
        if read_json(path) != value:
            raise OSError("Card metadata did not verify after writing")
    finally:
        if created and regular_file(temporary):
            temporary.unlink()


def metadata_temporary(path):
    return path.with_name(f".{path.name}.pending")


@contextmanager
def checked_path(root, relative, *, create=False, internal=False):
    """Hold Windows parent handles without delete sharing through a file operation."""
    from contextlib import ExitStack
    from .volumes import pin_directory

    parts = permit_internal(relative) if internal else validated_content(relative)
    if len(str(root.joinpath(*parts)).encode("utf-16-le")) // 2 >= 250:
        raise ValueError(f"Destination path is too long: {relative}")
    with ExitStack() as pins:
        cursor = root
        pins.enter_context(pin_directory(cursor))
        for part in parts[:-1]:
            cursor /= part
            try:
                pins.enter_context(pin_directory(cursor))
            except FileNotFoundError:
                if not create:
                    yield None
                    return
                cursor.mkdir()
                pins.enter_context(pin_directory(cursor))
        yield cursor / parts[-1]


def validate_map(files):
    if not isinstance(files, dict):
        raise ValueError("Invalid installation manifest")
    seen = set()
    for path, fingerprint in files.items():
        validated_content(path)
        if path.casefold() in seen or not isinstance(fingerprint, str) or not HEX_HASH.fullmatch(fingerprint):
            raise ValueError("Invalid or duplicate manifest entry")
        seen.add(path.casefold())


class SyncEngine:
    def __init__(self, library, enumerate_volumes, free=None, progress=None, fault=None, cancelled=None):
        self.library = library
        self.enumerate_volumes = enumerate_volumes
        self.free = free or (lambda root: shutil.disk_usage(root).free)
        self.progress = progress or (lambda message: None)
        self.fault = fault or (lambda step: None)
        self.cancelled = cancelled or (lambda: False)
        self.library.execute(JOURNAL)
        self.library.execute(INTENTS)

    def check_cancelled(self):
        if self.cancelled():
            raise OperationCancelled("Sync stopped at a safe point. Reconnect the same card to review or continue it.")

    def candidates(self):
        return list(self.enumerate_volumes())

    def marker(self, volume):
        with checked_path(volume.root, MARKER, internal=True) as path:
            marker = read_json(path)
        if marker is None:
            return None
        try:
            if marker["version"] == 1 and str(UUID(marker["uuid"])) == marker["uuid"]:
                return marker["uuid"]
        except (KeyError, ValueError, TypeError, AttributeError):
            pass
        raise ValueError("Malformed card identity marker")

    def find_volume(self, token, volumes):
        matches = [volume for volume in volumes if volume.token == token]
        if len(matches) != 1:
            raise ValueError("Destination is unavailable or ambiguous")
        return matches[0]

    def register(self, device, token):
        profile = self.library.device(device)
        if profile["archived_at"] is not None:
            raise ValueError("Restore this device before registering a card")
        volume = self.find_volume(token, self.candidates())
        from .volumes import verify_binding
        verify_binding(volume)
        if self.marker(volume) is not None:
            raise ValueError("The selected card already contains an identity")
        reservation = volume.root / CONTROL
        registered = self.library.rows("SELECT * FROM card WHERE device=?", (device,))
        if self.library.rows("SELECT 1 FROM card WHERE volume=? AND device<>?", (token, device)):
            raise ValueError("The selected volume is reserved for a different device")
        if registered:
            row = registered[0]
            if row["volume"] != token or row["accepted_manifest"] != "{}" or self.pending(device):
                raise ValueError("Device already has a card with a different or previously used identity")
            identity = row["identity"]
            if reservation.exists():
                verify_directory(reservation)
                if any(path.name != ".identity.json.pending" for path in reservation.iterdir()):
                    raise ValueError("Card control directory contains unexpected files")
        else:
            if reservation.exists():
                verify_directory(reservation)
                if any(reservation.iterdir()):
                    raise ValueError("Card control directory contains unexpected files")
            identity = str(uuid4())
            self.library.execute("INSERT INTO card(device,identity,volume) VALUES (?,?,?)",
                                 (device, identity, token))
        with checked_path(volume.root, MARKER, create=True, internal=True) as path:
            write_json(path, {"version": 1, "uuid": identity})
        return identity

    def replace_card(self, device, token):
        """Bind a new, unregistered card while retaining the old card record."""
        profile = self.library.device(device)
        if profile["archived_at"] is not None:
            raise ValueError("Restore this device before replacing its card")
        old = self.library.rows("SELECT * FROM card WHERE device=?", (device,))
        if not old:
            raise ValueError("This device has no registered card to replace")
        if self.pending(device):
            raise ValueError("Recover the pending transfer before replacing this card")
        if old[0]["volume"] == token:
            raise ValueError("Choose a different card for replacement")
        volume = self.find_volume(token, self.candidates())
        from .volumes import verify_binding
        verify_binding(volume)
        if self.marker(volume) is not None:
            raise ValueError("The replacement card already has an identity")
        if self.library.rows("SELECT 1 FROM card WHERE volume=? AND device<>?", (token, device)):
            raise ValueError("The replacement card is registered to another device")
        self.library.replace_card_registration(device)
        return self.register(device, token)

    def resolve(self, device, expected_token=None):
        profile = self.library.device(device)
        if profile["archived_at"] is not None:
            raise ValueError("Restore this device before synchronizing its card")
        rows = self.library.rows("SELECT * FROM card WHERE device=?", (device,))
        if not rows:
            raise ValueError("Register this device's GAMES card first")
        card = rows[0]
        if expected_token is not None and expected_token != card["volume"]:
            raise ValueError("Selected card does not belong to this device")
        volumes = self.candidates()
        selected = self.find_volume(card["volume"], volumes)
        matches = []
        for volume in volumes:
            try:
                marker = self.marker(volume)
            except (ValueError, OSError):
                if volume.token == selected.token:
                    raise
                continue
            if marker == card["identity"]:
                matches.append(volume)
        if len(matches) != 1 or matches[0] != selected:
            raise ValueError("Registered card identity is missing, mismatched, or duplicated")
        return selected, card

    def same_card(self, volume, identity):
        # The Windows adapter checks volume binding by GUID instead of running
        # full Windows storage inventory for every streamed chunk.
        from .volumes import verify_binding
        verify_binding(volume)
        if self.marker(volume) != identity:
            raise ValueError("Destination identity changed during synchronization")

    def manifest(self, root, identity):
        with checked_path(root, MANIFEST, internal=True) as path:
            value = read_json(path)
        if value is None:
            return {}
        if value.get("version") != 1 or value.get("uuid") != identity:
            raise ValueError("Installation manifest belongs to a different card")
        files = value.get("files")
        validate_map(files)
        return files

    def pending(self, device):
        result = self.library.rows("SELECT body FROM sync_transaction WHERE device=?", (device,))
        return json.loads(result[0]["body"]) if result else None

    def fingerprint(self, root, relative, internal=False):
        with checked_path(root, relative, internal=internal) as path:
            return digest(path) if regular_file(path) else None

    def preview(self, device, wanted, token=None):
        volume, card = self.resolve(device, token)
        if self.pending(device):
            raise ValueError("This card has a pending transfer. Review and resume it first.")
        previous = json.loads(card["accepted_manifest"])
        validate_map(previous)
        actual = self.manifest(volume.root, card["identity"])
        if actual != previous:
            raise ValueError("Card and library installation records disagree")
        desired = {name: entry.checksum for name, entry in wanted.items()}
        validate_map(desired)
        prior_case = {name.casefold(): name for name in previous}
        changes = {}
        required = 0
        for name in sorted(set(previous) | set(wanted)):
            if name in wanted and name.casefold() in prior_case and prior_case[name.casefold()] != name:
                raise ValueError(f"Case-only rename requires an intermediate sync: {name}")
            before = previous.get(name)
            after = desired.get(name)
            on_card = self.fingerprint(volume.root, name)
            if on_card is not None and on_card != before:
                raise ValueError(f"Unowned or modified destination file: {name}")
            if before != after or (after and on_card is None):
                changes[name] = {"old": before, "new": after}
                if after:
                    size = wanted[name].size
                    required += ((size + volume.cluster - 1) // volume.cluster) * volume.cluster
        if changes:
            required += 12 * volume.cluster + 1024 * len(changes)
        return Plan(device, volume.token, card["identity"], previous, wanted, changes,
                    required, self.free(volume.root))

    def apply(self, plan):
        self.check_cancelled()
        fresh = self.preview(plan.device, plan.wanted, plan.token)
        if (fresh.identity, fresh.changes, fresh.previous) != (plan.identity, plan.changes, plan.previous):
            raise ValueError("Destination changed after preview. Preview again.")
        if fresh.required > fresh.available:
            raise ValueError("Insufficient free space to stage and verify this collection")
        if not fresh.changes:
            return
        body = {
            "tx": uuid4().hex, "identity": plan.identity, "previous": plan.previous,
            "desired": {name: entry.checksum for name, entry in plan.wanted.items()},
            "changes": plan.changes,
            "sources": {name: [str(entry.source), entry.size] for name, entry in plan.wanted.items()
                        if name in plan.changes},
        }
        self.library.execute("INSERT INTO sync_transaction VALUES (?,?)", (plan.device, encode(body).decode("utf-8")))
        self.resume(plan.device, plan.token)

    def stage(self, volume, identity, relative, entry):
        self.same_card(volume, identity)
        with checked_path(volume.root, relative, create=True, internal=True) as target:
            if regular_file(target):
                if digest(target) == entry.checksum:
                    return
                target.unlink()
            if not entry.source.is_file() or entry.source.stat().st_size != entry.size:
                raise ValueError("Transfer source is missing or changed")
            with entry.source.open("rb") as source, target.open("xb") as output:
                copied = 0
                next_update = 16 * CHUNK
                while True:
                    self.check_cancelled()
                    block = source.read(CHUNK)
                    if not block:
                        break
                    output.write(block)
                    copied += len(block)
                    if copied >= next_update:
                        self.progress(f"Transferred {copied / 2**20:,.0f} / {entry.size / 2**20:,.0f} MiB")
                        next_update += 16 * CHUNK
                    self.fault("chunk")
                self.check_cancelled()
                output.flush()
                os.fsync(output.fileno())
            self.same_card(volume, identity)
            if digest(target) != entry.checksum:
                raise ValueError("Staged transfer checksum mismatch")

    def publish(self, volume, tx, name, entry, staged, rollback):
        before, after = entry["old"], entry["new"]
        with (checked_path(volume.root, name, create=bool(after)) as target,
              checked_path(volume.root, staged, internal=True) as new_file,
              checked_path(volume.root, rollback, internal=True) as old_file):
            current = digest(target) if regular_file(target) else None
            old = digest(old_file) if regular_file(old_file) else None
            if old is not None and old != before:
                raise ValueError(f"Unexpected recovery file for {name}")
            if current is not None and current not in (before, after):
                raise ValueError(f"Destination changed during synchronization: {name}")
            if current == after:
                if after != before and after and (
                    regular_file(new_file) or not self.library.rows(
                        "SELECT 1 FROM sync_intent WHERE tx=? AND name=?", (tx, name))
                ):
                    raise ValueError(f"Unowned destination appeared during synchronization: {name}")
                return
            if after and (not regular_file(new_file) or digest(new_file) != after):
                raise ValueError(f"Unverified staged file: {name}")
            self.library.execute("INSERT OR IGNORE INTO sync_intent VALUES (?,?)", (tx, name))
            if current and current == before:
                if old is not None:
                    raise ValueError(f"Ambiguous original and recovery files: {name}")
                rename_new(target, old_file)
                if digest(old_file) != before:
                    if not target.exists():
                        rename_new(old_file, target)
                    raise ValueError(f"Original changed during transfer: {name}")
                self.fault("old_moved")
            if after:
                rename_new(new_file, target)
                if digest(target) != after:
                    raise ValueError(f"Published checksum mismatch: {name}")
            self.fault("published")

    def resume(self, device, token=None):
        self.check_cancelled()
        volume, card = self.resolve(device, token)
        body = self.pending(device)
        if not body or body["identity"] != card["identity"]:
            raise ValueError("No valid pending transaction for this card")
        if body.get("discard"):
            self.cleanup_staging(device, volume, body)
            return
        previous, desired = body["previous"], body["desired"]
        validate_map(previous)
        validate_map(desired)
        identity = card["identity"]
        central = json.loads(card["accepted_manifest"])
        actual = self.manifest(volume.root, identity)
        if central not in (previous, desired) or actual not in (previous, desired):
            raise ValueError("Unexpected manifest revision during recovery")
        base = f"{CONTROL}/{body['tx']}"
        journal_name = base + "/journal.json"
        journal = {key: body[key] for key in ("tx", "identity", "previous", "desired", "changes")}
        with checked_path(volume.root, journal_name, create=True, internal=True) as path:
            existing = read_json(path)
            if existing is None:
                write_json(path, journal)
            elif existing != journal:
                raise ValueError("Card journal differs from the library transaction")

        entries = sorted(body["changes"].items())
        for index, (name, change) in enumerate(entries):
            self.check_cancelled()
            if not change["new"] or self.fingerprint(volume.root, name) == change["new"]:
                continue
            self.progress(f"Staging {index + 1}/{len(entries)} · {name}")
            source, size = body["sources"][name]
            self.stage(volume, identity, f"{base}/{index}.new",
                       WantedFile(Path(source), change["new"], size))
        self.fault("staged")
        self.check_cancelled()
        self.resolve(device, volume.token)
        for index, (name, change) in enumerate(entries):
            self.check_cancelled()
            self.same_card(volume, identity)
            self.progress(f"Applying {index + 1}/{len(entries)} · {name}")
            self.publish(volume, body["tx"], name, change, f"{base}/{index}.new", f"{base}/{index}.old")
        self.progress("Verifying the installed collection")
        for name in set(previous) | set(desired):
            self.same_card(volume, identity)
            if self.fingerprint(volume.root, name) != desired.get(name):
                raise ValueError(f"Final installation verification failed: {name}")
        if actual != desired:
            with checked_path(volume.root, MANIFEST, internal=True) as path:
                if self.manifest(volume.root, identity) != previous:
                    raise ValueError("Card manifest changed during synchronization")
                write_json(path, {"version": 1, "uuid": identity, "files": desired}, replace=path.exists())
        self.fault("manifest_written")
        self.library.execute("UPDATE card SET accepted_manifest=? WHERE device=?",
                             (encode(desired).decode("utf-8"), device))
        self.fault("receipt_written")
        self.check_cancelled()
        for index, (name, change) in enumerate(entries):
            for suffix, expected in (("new", change["new"]), ("old", change["old"])):
                self.same_card(volume, identity)
                with checked_path(volume.root, f"{base}/{index}.{suffix}", internal=True) as path:
                    if regular_file(path):
                        if not expected or digest(path) != expected:
                            raise ValueError(f"Unexpected temporary file for {name}")
                        path.unlink()
        with checked_path(volume.root, journal_name, internal=True) as path:
            if read_json(path) != journal:
                raise ValueError("Unexpected journal during cleanup")
            temporary = metadata_temporary(path)
            if regular_file(temporary):
                temporary.unlink()
            path.unlink()
        self.same_card(volume, identity)
        folder = volume.root / CONTROL / body["tx"]
        verify_directory(folder)
        folder.rmdir()
        with self.library.connect() as db:
            db.execute("DELETE FROM sync_intent WHERE tx=?", (body["tx"],))
            db.execute("DELETE FROM sync_transaction WHERE device=?", (device,))

    def discard_staging(self, device, token=None):
        volume, card = self.resolve(device, token)
        body = self.pending(device)
        if not body or body["identity"] != card["identity"]:
            raise ValueError("No valid pending transaction for this card")
        if self.library.rows("SELECT 1 FROM sync_intent WHERE tx=?", (body["tx"],)):
            raise ValueError("This transfer began publishing files and must be recovered.")
        if self.manifest(volume.root, card["identity"]) != body["previous"]:
            raise ValueError("The published manifest has changed. Review the pending transfer.")
        body["discard"] = True
        self.library.execute("UPDATE sync_transaction SET body=? WHERE device=?",
                             (encode(body).decode("utf-8"), device))
        self.cleanup_staging(device, volume, body)

    def cleanup_staging(self, device, volume, body):
        identity = body["identity"]
        self.same_card(volume, identity)
        base = f"{CONTROL}/{body['tx']}"
        journal = {key: body[key] for key in ("tx", "identity", "previous", "desired", "changes")}
        journal_name = base + "/journal.json"
        with checked_path(volume.root, journal_name, internal=True) as path:
            recorded = read_json(path)
            if recorded is not None and recorded != journal:
                raise ValueError("The card journal differs from the library transaction")
        for index in range(len(body["changes"])):
            if self.fingerprint(volume.root, f"{base}/{index}.old", internal=True):
                raise ValueError("A rollback file requires recovery. Nothing was discarded.")
        for index in range(len(body["changes"])):
            with checked_path(volume.root, f"{base}/{index}.new", internal=True) as path:
                if regular_file(path):
                    path.unlink()
        with checked_path(volume.root, journal_name, internal=True) as path:
            if path is not None:
                temporary = metadata_temporary(path)
                if regular_file(temporary):
                    temporary.unlink()
            if regular_file(path):
                path.unlink()
        folder = volume.root / CONTROL / body["tx"]
        if folder.exists():
            verify_directory(folder)
            folder.rmdir()
        self.library.execute("DELETE FROM sync_transaction WHERE device=?", (device,))
