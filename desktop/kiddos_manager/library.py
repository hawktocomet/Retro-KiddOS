"""Local library and collection persistence."""
from contextlib import contextmanager
from hashlib import file_digest
from pathlib import Path
import sqlite3
import unicodedata

DEVICES = ("Blue", "Purple", "Green")
KINDS = ("game", "movie", "track", "episode", "playlist", "season")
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
CREATE TABLE item (
 id INTEGER PRIMARY KEY, kind TEXT NOT NULL, title TEXT NOT NULL,
 source TEXT, platform TEXT, artwork TEXT, artwork_name TEXT,
 prepared TEXT, fingerprint TEXT, output_hash TEXT, profile TEXT,
 status TEXT NOT NULL DEFAULT 'pending', detail TEXT NOT NULL DEFAULT '',
 group_name TEXT, number INTEGER,
 UNIQUE(kind, source)
);
CREATE TABLE membership (
 container INTEGER NOT NULL REFERENCES item(id), member INTEGER NOT NULL REFERENCES item(id),
 position INTEGER NOT NULL, PRIMARY KEY(container, position)
);
CREATE TABLE collection (
 device TEXT NOT NULL, item INTEGER NOT NULL REFERENCES item(id), PRIMARY KEY(device,item)
);
CREATE TABLE card (
 device TEXT PRIMARY KEY, identity TEXT NOT NULL UNIQUE, volume TEXT, accepted_manifest TEXT NOT NULL DEFAULT '{}'
);
CREATE TABLE activity (
 id INTEGER PRIMARY KEY, operation TEXT NOT NULL, message TEXT NOT NULL,
 time TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE preference (key TEXT PRIMARY KEY, value TEXT NOT NULL);
PRAGMA user_version=1;
"""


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
            elif version != 1:
                raise ValueError(f"Unsupported library database version {version}")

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
        if device not in DEVICES or self.item(item_id)["kind"] not in ("game", "movie", "playlist", "season"):
            raise ValueError("Choose an assignable item and device")
        if enabled:
            self.execute("INSERT OR IGNORE INTO collection VALUES (?,?)", (device, item_id))
        else:
            self.execute("DELETE FROM collection WHERE device=? AND item=?", (device, item_id))

    def assigned(self, device):
        return self.rows("""SELECT item.* FROM item JOIN collection ON item.id=collection.item
                            WHERE collection.device=? ORDER BY item.kind,item.title""", (device,))
