"""Local library and collection persistence."""
from contextlib import contextmanager
from datetime import datetime, timezone
from hashlib import file_digest
from pathlib import Path
import os
import re
import sqlite3
import unicodedata
from uuid import UUID, uuid4

KINDS = ("game", "movie", "track", "episode", "playlist", "season")
ASSIGNABLE = ("game", "movie", "playlist", "season")
LEGACY_ACCENTS = {"blue": "#4685E8", "purple": "#9065D6", "green": "#32936F"}
PLATFORMS = {
    "gb": {".gb", ".zip"}, "gbc": {".gbc", ".zip"},
    "gba": {".gba", ".zip"}, "nes": {".nes", ".zip"},
    "snes": {".sfc", ".smc", ".zip"},
    "genesis": {".gen", ".md", ".smd", ".bin", ".zip"},
    "ngp": {".ngp", ".zip"}, "ngpc": {".ngc", ".zip"},
    "arcade": {".zip", ".7z"},
}
VIDEO = {".mp4", ".mkv", ".avi", ".mov", ".m4v", ".webm", ".ts", ".mpeg", ".mpg"}
AUDIO = {".mp3", ".m4a", ".aac", ".flac", ".ogg", ".opus", ".wav", ".wma", ".aiff"}
SCHEMA = """
CREATE TABLE managed_device (
 id TEXT PRIMARY KEY, name TEXT NOT NULL, accent TEXT,
 created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
 last_sync_at TEXT, last_sync_summary TEXT NOT NULL DEFAULT '', archived_at TEXT
);
CREATE TABLE item (
 id INTEGER PRIMARY KEY, kind TEXT NOT NULL, title TEXT NOT NULL,
 source TEXT, platform TEXT, artwork TEXT, artwork_name TEXT,
 prepared TEXT, fingerprint TEXT, output_hash TEXT, profile TEXT,
 status TEXT NOT NULL DEFAULT 'pending', detail TEXT NOT NULL DEFAULT '',
 group_name TEXT, number INTEGER, album TEXT, artist TEXT, album_mbid TEXT,
 UNIQUE(kind, source)
);
CREATE TABLE membership (
 container INTEGER NOT NULL REFERENCES item(id), member INTEGER NOT NULL REFERENCES item(id),
 position INTEGER NOT NULL, PRIMARY KEY(container, position)
);
CREATE TABLE collection (
 device TEXT NOT NULL REFERENCES managed_device(id),
 item INTEGER NOT NULL REFERENCES item(id), PRIMARY KEY(device,item)
);
CREATE TABLE card (
 device TEXT PRIMARY KEY REFERENCES managed_device(id), identity TEXT NOT NULL UNIQUE,
 volume TEXT, accepted_manifest TEXT NOT NULL DEFAULT '{}'
);
CREATE TABLE card_history (
 id INTEGER PRIMARY KEY, device TEXT NOT NULL REFERENCES managed_device(id),
 identity TEXT NOT NULL UNIQUE, volume TEXT, accepted_manifest TEXT NOT NULL,
 retired_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE featured (
 device TEXT NOT NULL REFERENCES managed_device(id), kind TEXT NOT NULL,
 item INTEGER NOT NULL REFERENCES item(id), PRIMARY KEY(device,kind)
);
CREATE TABLE activity (
 id INTEGER PRIMARY KEY, operation TEXT NOT NULL, message TEXT NOT NULL,
 time TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE preference (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE artwork_cache (
 cache_key TEXT PRIMARY KEY, body TEXT NOT NULL, expires_at TEXT NOT NULL
);
CREATE TABLE acquired_art (
 source_url TEXT PRIMARY KEY, artwork TEXT NOT NULL, provider TEXT NOT NULL,
 page_url TEXT NOT NULL DEFAULT '', creator TEXT NOT NULL DEFAULT '',
 license TEXT NOT NULL DEFAULT '', license_url TEXT NOT NULL DEFAULT '',
 attribution TEXT NOT NULL DEFAULT '', cached_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE item_artwork_source (
 item INTEGER NOT NULL REFERENCES item(id) ON DELETE CASCADE,
 source_url TEXT NOT NULL REFERENCES acquired_art(source_url), PRIMARY KEY(item,source_url)
);
PRAGMA user_version=3;
"""

V1_TABLES = {
    "item", "membership", "collection", "card", "activity", "preference",
}


def digest(path):
    with path.open("rb") as stream:
        return file_digest(stream, "sha256").hexdigest()


def clean_name(value):
    name = unicodedata.normalize("NFC", str(value)).strip()
    for character in '<>:"/\\|?*':
        name = name.replace(character, "_")
    name = "".join("_" if ord(char) < 32 else char for char in name)
    name = name[:120].rstrip(" .").lstrip(".")
    reserved = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$",
                *(f"{prefix}{number}" for prefix in ("COM", "LPT")
                  for number in "0123456789¹²³")}
    if not name or name.partition(".")[0].rstrip().upper() in reserved:
        return "_" + name
    return name


class Library:
    def __init__(self, root):
        self.root = Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True)
        self.db = self.root / "library.sqlite3"
        self.art = self.root / "artwork"
        self.cache = self.root / "prepared"
        self.temp = self.root / "temporary"
        for folder in (self.art, self.cache, self.temp):
            folder.mkdir(exist_ok=True)
        with self.connect() as db:
            version = db.execute("PRAGMA user_version").fetchone()[0]
            if version == 0:
                db.executescript("BEGIN IMMEDIATE;\n" + SCHEMA + "\nCOMMIT;")
            elif version == 1:
                self._backup_v1()
                self._migrate_v1()
                self._backup_v2()
                self._migrate_v2()
            elif version == 2:
                self._backup_v2()
                self._migrate_v2()
            elif version == 3:
                return
            else:
                raise ValueError(f"Unsupported library database version {version}")

    @staticmethod
    def _sync_backup(backup):
        """Flush a verified backup, syncing its parent directory where supported."""
        with backup.open("r+b") as stream:
            os.fsync(stream.fileno())
        if os.name == "nt":
            return
        directory = os.open(backup.parent, os.O_RDONLY)
        try:
            os.fsync(directory)
        finally:
            os.close(directory)

    def _backup_v1(self):
        """Make a verified, immutable SQLite backup before a real v1 upgrade."""
        from time import time_ns

        backup = self.db.with_name(f"{self.db.name}.pre-v2-{time_ns()}.bak")
        source = sqlite3.connect(self.db, timeout=15)
        destination = sqlite3.connect(backup)
        try:
            source.backup(destination)
            result = destination.execute("PRAGMA integrity_check").fetchone()[0]
            version = destination.execute("PRAGMA user_version").fetchone()[0]
            if result != "ok" or version != 1:
                raise sqlite3.DatabaseError("The pre-migration library backup did not verify")
        except Exception:
            destination.close()
            source.close()
            backup.unlink(missing_ok=True)
            raise
        else:
            destination.close()
            source.close()
        self._sync_backup(backup)

    def _backup_v2(self):
        """Make and verify a recovery copy before artwork metadata migration."""
        from time import time_ns

        backup = self.db.with_name(f"{self.db.name}.pre-v3-{time_ns()}.bak")
        source = sqlite3.connect(self.db, timeout=15)
        destination = sqlite3.connect(backup)
        try:
            source.backup(destination)
            result = destination.execute("PRAGMA integrity_check").fetchone()[0]
            version = destination.execute("PRAGMA user_version").fetchone()[0]
            if result != "ok" or version != 2:
                raise sqlite3.DatabaseError("The pre-migration library backup did not verify")
        except Exception:
            destination.close()
            source.close()
            backup.unlink(missing_ok=True)
            raise
        else:
            destination.close()
            source.close()
        self._sync_backup(backup)

    def _migrate_v2(self):
        """Add portable track tags and reusable, attributed artwork caches."""
        with self.connect() as db:
            db.execute("BEGIN IMMEDIATE")
            try:
                db.execute("ALTER TABLE item ADD COLUMN album TEXT")
                db.execute("ALTER TABLE item ADD COLUMN artist TEXT")
                db.execute("ALTER TABLE item ADD COLUMN album_mbid TEXT")
                db.execute("""CREATE TABLE artwork_cache (
                    cache_key TEXT PRIMARY KEY, body TEXT NOT NULL, expires_at TEXT NOT NULL
                )""")
                db.execute("""CREATE TABLE acquired_art (
                    source_url TEXT PRIMARY KEY, artwork TEXT NOT NULL, provider TEXT NOT NULL,
                    page_url TEXT NOT NULL DEFAULT '', creator TEXT NOT NULL DEFAULT '',
                    license TEXT NOT NULL DEFAULT '', license_url TEXT NOT NULL DEFAULT '',
                    attribution TEXT NOT NULL DEFAULT '', cached_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
                )""")
                db.execute("""CREATE TABLE item_artwork_source (
                    item INTEGER NOT NULL REFERENCES item(id) ON DELETE CASCADE,
                    source_url TEXT NOT NULL REFERENCES acquired_art(source_url), PRIMARY KEY(item,source_url)
                )""")
                db.execute("PRAGMA user_version=3")
                db.commit()
            except Exception:
                db.rollback()
                raise

    @staticmethod
    def _device_columns(db):
        tables = db.execute("SELECT name FROM sqlite_master WHERE type='table'").fetchall()
        return [row[0] for row in tables
                if not row[0].startswith("sqlite_")
                and any(column[1] == "device" for column in db.execute(
                    f'PRAGMA table_info("{row[0]}")').fetchall())]

    @staticmethod
    def _has_table(db, name):
        return bool(db.execute("SELECT 1 FROM sqlite_master WHERE type='table' AND name=?", (name,)).fetchone())

    def _migrate_v1(self):
        """Upgrade v1 device-name keys to UUID profiles without dropping sync state."""
        with self.connect() as db:
            db.execute("BEGIN IMMEDIATE")
            try:
                db.execute("PRAGMA defer_foreign_keys=ON")
                tables = {row[0] for row in db.execute(
                    "SELECT name FROM sqlite_master WHERE type='table'")}
                if not V1_TABLES.issubset(tables):
                    raise sqlite3.DatabaseError("The v1 library schema is incomplete")

                collection_rows = db.execute("SELECT device,item FROM collection").fetchall()
                card_rows = db.execute("SELECT device,identity,volume,accepted_manifest FROM card").fetchall()
                transaction_rows = (db.execute("SELECT device,body FROM sync_transaction").fetchall()
                                    if "sync_transaction" in tables else [])
                keys = set()
                for table in self._device_columns(db):
                    keys.update(row[0] for row in db.execute(
                        f'SELECT DISTINCT device FROM "{table}" WHERE device IS NOT NULL'))
                mapping = {str(name): str(uuid4()) for name in sorted(keys, key=str)}
                db.execute("""CREATE TABLE managed_device (
                    id TEXT PRIMARY KEY, name TEXT NOT NULL, accent TEXT,
                    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
                    last_sync_at TEXT, last_sync_summary TEXT NOT NULL DEFAULT '', archived_at TEXT
                )""")
                for old_name, device_id in mapping.items():
                    name = old_name.strip() or "KiddOS handheld"
                    if not all(character.isprintable() for character in name):
                        name = "".join(character if character.isprintable() else " "
                                       for character in name).strip() or "KiddOS handheld"
                    name = name[:32]
                    accent = LEGACY_ACCENTS.get(old_name.casefold())
                    db.execute("INSERT INTO managed_device(id,name,accent) VALUES (?,?,?)",
                               (device_id, name, accent))

                # Tables outside the v1 core may hold device keys (for example,
                # an in-development featured table). Rewrite those keys too.
                for table in self._device_columns(db):
                    for old_name, device_id in mapping.items():
                        db.execute(f'UPDATE "{table}" SET device=? WHERE device=?',
                                   (device_id, old_name))

                db.execute("DROP TABLE collection")
                db.execute("""CREATE TABLE collection (
                    device TEXT NOT NULL REFERENCES managed_device(id),
                    item INTEGER NOT NULL REFERENCES item(id), PRIMARY KEY(device,item)
                )""")
                db.executemany("INSERT INTO collection(device,item) VALUES (?,?)",
                               [(mapping[str(row[0])], row[1]) for row in collection_rows])

                # Rebuild the card and transaction pair so their profile IDs
                # are checked by SQLite after migration. Intent rows are kept.
                if "sync_transaction" in tables:
                    db.execute("DROP TABLE sync_transaction")
                db.execute("DROP TABLE card")
                db.execute("""CREATE TABLE card (
                    device TEXT PRIMARY KEY REFERENCES managed_device(id),
                    identity TEXT NOT NULL UNIQUE, volume TEXT,
                    accepted_manifest TEXT NOT NULL DEFAULT '{}'
                )""")
                db.executemany("""INSERT INTO card(device,identity,volume,accepted_manifest)
                                   VALUES (?,?,?,?)""",
                               [(mapping[str(row[0])], row[1], row[2], row[3]) for row in card_rows])
                if "sync_transaction" in tables:
                    db.execute("""CREATE TABLE sync_transaction (
                        device TEXT PRIMARY KEY REFERENCES card(device), body TEXT NOT NULL
                    )""")
                    db.executemany("INSERT INTO sync_transaction(device,body) VALUES (?,?)",
                                   [(mapping[str(row[0])], row[1]) for row in transaction_rows])
                db.execute("""CREATE TABLE IF NOT EXISTS card_history (
                    id INTEGER PRIMARY KEY, device TEXT NOT NULL REFERENCES managed_device(id),
                    identity TEXT NOT NULL UNIQUE, volume TEXT, accepted_manifest TEXT NOT NULL,
                    retired_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
                )""")
                db.execute("""CREATE TABLE IF NOT EXISTS featured (
                    device TEXT NOT NULL REFERENCES managed_device(id), kind TEXT NOT NULL,
                    item INTEGER NOT NULL REFERENCES item(id), PRIMARY KEY(device,kind)
                )""")
                db.execute("PRAGMA user_version=2")
                violations = db.execute("PRAGMA foreign_key_check").fetchall()
                if violations:
                    raise sqlite3.IntegrityError("Foreign key check failed during device migration")
                db.commit()
            except Exception:
                db.rollback()
                raise

    @contextmanager
    def connect(self):
        db = sqlite3.connect(self.db, timeout=15)
        db.row_factory = sqlite3.Row
        try:
            db.execute("PRAGMA foreign_keys=ON")
            db.execute("PRAGMA journal_mode=WAL")
            with db:
                yield db
        finally:
            db.close()

    def rows(self, sql, args=()):
        with self.connect() as db:
            return db.execute(sql, args).fetchall()

    def execute(self, sql, args=()):
        with self.connect() as db:
            return db.execute(sql, args).lastrowid

    def item(self, item_id):
        return self.rows("SELECT * FROM item WHERE id=?", (item_id,))[0]

    def items(self, kind):
        return self.rows("SELECT * FROM item WHERE kind=? ORDER BY title COLLATE NOCASE,id", (kind,))

    def preference(self, key, default=""):
        rows = self.rows("SELECT value FROM preference WHERE key=?", (key,))
        return rows[0]["value"] if rows else default

    def set_preference(self, key, value):
        self.execute("INSERT OR REPLACE INTO preference VALUES (?,?)", (key, value))

    def cached_search(self, key):
        rows = self.rows("SELECT body,expires_at FROM artwork_cache WHERE cache_key=?", (key,))
        if not rows:
            return None
        from datetime import datetime, timezone
        if rows[0]["expires_at"] <= datetime.now(timezone.utc).isoformat():
            self.execute("DELETE FROM artwork_cache WHERE cache_key=?", (key,))
            return None
        return rows[0]["body"]

    def cache_search(self, key, body, expires_at):
        self.execute("INSERT OR REPLACE INTO artwork_cache(cache_key,body,expires_at) VALUES (?,?,?)",
                     (key, body, expires_at))

    def cached_artwork(self, source_url):
        rows = self.rows("SELECT * FROM acquired_art WHERE source_url=?", (source_url,))
        return rows[0] if rows else None

    def record_artwork(self, source_url, artwork, provider, *, page_url="", creator="",
                       license_name="", license_url="", attribution="", item=None):
        self.execute("""INSERT INTO acquired_art
            (source_url,artwork,provider,page_url,creator,license,license_url,attribution)
            VALUES (?,?,?,?,?,?,?,?)
            ON CONFLICT(source_url) DO UPDATE SET artwork=excluded.artwork,
                provider=excluded.provider,page_url=excluded.page_url,creator=excluded.creator,
                license=excluded.license,license_url=excluded.license_url,
                attribution=excluded.attribution,cached_at=CURRENT_TIMESTAMP""",
                     (source_url, artwork, provider, page_url, creator, license_name,
                      license_url, attribution))
        if item is not None:
            self.execute("INSERT OR REPLACE INTO item_artwork_source(item,source_url) VALUES (?,?)",
                         (item, source_url))

    def artwork_credit(self, artwork=None, *, item=None):
        rows = self.artwork_credits(artwork, item=item)
        return rows[0] if rows else None

    def artwork_credits(self, artwork=None, *, item=None):
        if item is not None:
            return self.rows("""SELECT acquired_art.* FROM acquired_art
                JOIN item_artwork_source ON item_artwork_source.source_url=acquired_art.source_url
                WHERE item_artwork_source.item=? ORDER BY acquired_art.provider,acquired_art.creator""",
                             (item,))
        return self.rows("SELECT * FROM acquired_art WHERE artwork=? ORDER BY cached_at DESC",
                         (artwork,))

    def copy_artwork_credit(self, source_item, target_item):
        self.execute("""INSERT OR IGNORE INTO item_artwork_source(item,source_url)
            SELECT ?,source_url FROM item_artwork_source WHERE item=?""", (target_item, source_item))

    def log(self, operation, message):
        self.execute("INSERT INTO activity(operation,message) VALUES (?,?)", (operation, message))

    def import_file(self, kind, source):
        if kind not in KINDS[:4]:
            raise ValueError("Select a media category")
        path = Path(source).resolve(strict=True)
        if not path.is_file() or path.is_relative_to(self.root):
            raise ValueError("Choose an original file outside the managed library directory")
        ext = path.suffix.lower()
        candidates = [key for key, extensions in PLATFORMS.items() if ext in extensions]
        platform = candidates[0] if len(candidates) == 1 else None
        if kind == "game" and not candidates:
            raise ValueError("Unsupported ROM extension")
        if kind in ("movie", "episode") and ext not in VIDEO:
            raise ValueError("Unsupported video extension")
        if kind == "track" and ext not in AUDIO:
            raise ValueError("Unsupported audio extension")
        with self.connect() as db:
            cursor = db.execute(
                """INSERT INTO item(kind,title,source,platform) VALUES (?,?,?,?)
                   ON CONFLICT(kind,source) DO NOTHING""", (kind, path.stem, str(path),
                   platform if kind == "game" else None))
            row = db.execute("SELECT id FROM item WHERE kind=? AND source=?", (kind, str(path))).fetchone()
            return row["id"], cursor.rowcount == 1

    def container(self, kind, title, members, group=None, number=None):
        if kind not in ("playlist", "season") or not title.strip():
            raise ValueError("Provide a name")
        if kind == "season" and (not group or number is None or not 0 <= number <= 99):
            raise ValueError("Provide a show and a season number from 0 to 99")
        with self.connect() as db:
            item_id = db.execute(
                "INSERT INTO item(kind,title,group_name,number,status) VALUES (?,?,?,?,?)",
                (kind, title.strip(), group, number, "container")).lastrowid
            self._members(db, item_id, members, kind)
        return item_id

    def _members(self, db, container, members, kind):
        expected = "track" if kind == "playlist" else "episode"
        for position, member in enumerate(members, 1):
            item = db.execute("SELECT kind FROM item WHERE id=?", (member,)).fetchone()
            if not item or item["kind"] != expected:
                raise ValueError(f"Expected {expected} membership")
            db.execute("INSERT INTO membership VALUES (?,?,?)", (container, member, position))

    def set_members(self, container, members):
        with self.connect() as db:
            item = db.execute("SELECT kind FROM item WHERE id=?", (container,)).fetchone()
            if not item or item["kind"] not in ("playlist", "season"):
                raise ValueError("Select a playlist or season")
            db.execute("DELETE FROM membership WHERE container=?", (container,))
            self._members(db, container, members, item["kind"])

    def members(self, container):
        return self.rows("""SELECT item.* FROM item JOIN membership ON item.id=membership.member
                            WHERE membership.container=? ORDER BY position""", (container,))

    def assign(self, device, item_id, enabled=True):
        self.device(device)
        if self.item(item_id)["kind"] not in ASSIGNABLE:
            raise ValueError("Choose an assignable item and device")
        if enabled:
            self.execute("INSERT OR IGNORE INTO collection VALUES (?,?)", (device, item_id))
        else:
            with self.connect() as db:
                db.execute("DELETE FROM featured WHERE device=? AND item=?", (device, item_id))
                db.execute("DELETE FROM collection WHERE device=? AND item=?", (device, item_id))

    def assigned(self, device):
        return self.rows("""SELECT item.* FROM item JOIN collection ON item.id=collection.item
                            WHERE collection.device=? ORDER BY item.kind,item.title""", (device,))

    def devices(self, include_archived=False):
        where = "" if include_archived else "WHERE archived_at IS NULL"
        return self.rows(f"SELECT * FROM managed_device {where} ORDER BY name COLLATE NOCASE,created_at,id")

    def device(self, device_id):
        rows = self.rows("SELECT * FROM managed_device WHERE id=?", (device_id,))
        if not rows:
            raise ValueError("Choose a managed device")
        return rows[0]

    @staticmethod
    def validate_device_name(name):
        name = str(name).strip()
        if not 1 <= len(name) <= 32 or not all(character.isprintable() for character in name):
            raise ValueError("Use a device name from 1 to 32 printable characters")
        return name

    def create_device(self, name, accent=None, device_id=None):
        name = self.validate_device_name(name)
        if accent is not None and not re.fullmatch(r"#[0-9A-Fa-f]{6}", accent):
            raise ValueError("Choose a valid six-digit accent color")
        if any(row["name"].casefold() == name.casefold()
               for row in self.devices(include_archived=True)):
            raise ValueError("A device already uses that name")
        device_id = str(UUID(device_id)) if device_id else str(uuid4())
        self.execute("INSERT INTO managed_device(id,name,accent) VALUES (?,?,?)",
                     (device_id, name, accent.upper() if accent else None))
        return device_id

    def update_device(self, device_id, *, name=None, accent=...):
        current = self.device(device_id)
        new_name = self.validate_device_name(name) if name is not None else current["name"]
        if any(row["id"] != device_id and row["name"].casefold() == new_name.casefold()
               for row in self.devices(include_archived=True)):
            raise ValueError("A device already uses that name")
        new_accent = current["accent"] if accent is ... else accent
        if new_accent is not None and not re.fullmatch(r"#[0-9A-Fa-f]{6}", new_accent):
            raise ValueError("Choose a valid six-digit accent color")
        self.execute("UPDATE managed_device SET name=?,accent=? WHERE id=?",
                     (new_name, new_accent.upper() if new_accent else None, device_id))

    def archive_device(self, device_id):
        self.device(device_id)
        if self._has_table_in_library("sync_transaction") and self.rows(
                "SELECT 1 FROM sync_transaction WHERE device=?", (device_id,)):
            raise ValueError("Review or recover this device's pending transfer before removing it")
        self.execute("UPDATE managed_device SET archived_at=COALESCE(archived_at,CURRENT_TIMESTAMP) WHERE id=?",
                     (device_id,))

    def _has_table_in_library(self, name):
        return bool(self.rows("SELECT 1 FROM sqlite_master WHERE type='table' AND name=?", (name,)))

    def restore_device(self, device_id):
        self.device(device_id)
        self.execute("UPDATE managed_device SET archived_at=NULL WHERE id=?", (device_id,))

    def replace_card_registration(self, device_id):
        """Retire the active card binding without touching the card or collection."""
        self.device(device_id)
        with self.connect() as db:
            has_transaction_table = self._has_table(db, "sync_transaction")
            pending = (db.execute("SELECT 1 FROM sync_transaction WHERE device=?", (device_id,)).fetchone()
                       if has_transaction_table else None)
            if pending:
                raise ValueError("Recover the pending transfer before replacing this card")
            row = db.execute("SELECT * FROM card WHERE device=?", (device_id,)).fetchone()
            if not row:
                return
            db.execute("""INSERT INTO card_history(device,identity,volume,accepted_manifest)
                           VALUES (?,?,?,?)""",
                       (row["device"], row["identity"], row["volume"], row["accepted_manifest"]))
            db.execute("DELETE FROM card WHERE device=?", (device_id,))

    def record_sync(self, device_id, summary=""):
        self.device(device_id)
        timestamp = datetime.now(timezone.utc).isoformat(timespec="seconds")
        self.execute("UPDATE managed_device SET last_sync_at=?,last_sync_summary=? WHERE id=?",
                     (timestamp, str(summary), device_id))

    def set_featured(self, device_id, item_id):
        self.device(device_id)
        row = self.item(item_id)
        if row["kind"] not in ASSIGNABLE:
            raise ValueError("Choose a game, movie, playlist, or TV season")
        if not self.rows("SELECT 1 FROM collection WHERE device=? AND item=?", (device_id, item_id)):
            raise ValueError("Add this item to the device collection before featuring it")
        self.execute("INSERT OR REPLACE INTO featured(device,kind,item) VALUES (?,?,?)",
                     (device_id, row["kind"], item_id))

    def clear_featured(self, device_id, kind):
        self.device(device_id)
        if kind not in ASSIGNABLE:
            raise ValueError("Choose a valid category")
        self.execute("DELETE FROM featured WHERE device=? AND kind=?", (device_id, kind))

    def featured_item(self, device_id, kind):
        rows = self.rows("""SELECT item.* FROM featured JOIN item ON item.id=featured.item
                            WHERE featured.device=? AND featured.kind=?""", (device_id, kind))
        return rows[0] if rows else None

    def item_impact(self, item_id):
        item = self.item(item_id)
        direct = self.rows("""SELECT managed_device.name FROM collection
            JOIN managed_device ON managed_device.id=collection.device
            WHERE collection.item=? ORDER BY managed_device.name COLLATE NOCASE""", (item_id,))
        containers = self.rows("""SELECT DISTINCT parent.title,managed_device.name AS device_name
            FROM membership JOIN item AS parent ON parent.id=membership.container
            JOIN collection ON collection.item=parent.id
            JOIN managed_device ON managed_device.id=collection.device
            WHERE membership.member=? ORDER BY parent.title,managed_device.name""", (item_id,))
        return {"item": item, "devices": [row["name"] for row in direct],
                "containers": [(row["title"], row["device_name"]) for row in containers]}

    def remove_item(self, item_id):
        impact = self.item_impact(item_id)
        item = impact["item"]
        if self._has_table_in_library("sync_transaction") and self.rows("SELECT 1 FROM sync_transaction"):
            raise ValueError("Review pending sync recovery before removing shared entertainment")
        prepared, artwork = item["prepared"], item["artwork"]
        remove_prepared = remove_artwork = False
        with self.connect() as db:
            db.execute("DELETE FROM membership WHERE container=? OR member=?", (item_id, item_id))
            db.execute("DELETE FROM collection WHERE item=?", (item_id,))
            db.execute("DELETE FROM featured WHERE item=?", (item_id,))
            db.execute("DELETE FROM item WHERE id=?", (item_id,))
            remove_prepared = bool(prepared and not db.execute(
                "SELECT 1 FROM item WHERE prepared=?", (prepared,)).fetchone())
            remove_artwork = bool(artwork and not db.execute(
                "SELECT 1 FROM item WHERE artwork=?", (artwork,)).fetchone())
        if remove_prepared:
            (self.cache / prepared).unlink(missing_ok=True)
        if remove_artwork:
            (self.art / artwork).unlink(missing_ok=True)
        self.log("Library item removed", item["title"])
        return impact
