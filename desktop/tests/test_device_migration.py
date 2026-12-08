"""Versioned device-profile migration and dynamic profile behavior."""
from pathlib import Path
import json
import sqlite3
from tempfile import TemporaryDirectory
from uuid import UUID, uuid4
import unittest
from unittest.mock import patch

from kiddos_manager.library import Library


V1_SCHEMA = """
CREATE TABLE item (
 id INTEGER PRIMARY KEY, kind TEXT NOT NULL, title TEXT NOT NULL,
 source TEXT, platform TEXT, artwork TEXT, artwork_name TEXT,
 prepared TEXT, fingerprint TEXT, output_hash TEXT, profile TEXT,
 status TEXT NOT NULL DEFAULT 'pending', detail TEXT NOT NULL DEFAULT '',
 group_name TEXT, number INTEGER, UNIQUE(kind, source)
);
CREATE TABLE membership (
 container INTEGER NOT NULL REFERENCES item(id), member INTEGER NOT NULL REFERENCES item(id),
 position INTEGER NOT NULL, PRIMARY KEY(container, position)
);
CREATE TABLE collection (
 device TEXT NOT NULL, item INTEGER NOT NULL REFERENCES item(id), PRIMARY KEY(device,item)
);
CREATE TABLE card (
 device TEXT PRIMARY KEY, identity TEXT NOT NULL UNIQUE, volume TEXT,
 accepted_manifest TEXT NOT NULL DEFAULT '{}'
);
CREATE TABLE activity (id INTEGER PRIMARY KEY, operation TEXT NOT NULL, message TEXT NOT NULL,
 time TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);
CREATE TABLE preference (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE sync_transaction (device TEXT PRIMARY KEY REFERENCES card(device), body TEXT NOT NULL);
CREATE TABLE sync_intent (tx TEXT NOT NULL, name TEXT NOT NULL, PRIMARY KEY(tx,name));
CREATE TABLE featured (device TEXT NOT NULL, kind TEXT NOT NULL, item INTEGER NOT NULL,
 PRIMARY KEY(device,kind));
PRAGMA user_version=1;
"""


class DeviceMigrationTests(unittest.TestCase):
    def test_backup_flush_skips_unavailable_windows_directory_fsync(self):
        with TemporaryDirectory() as temporary:
            backup = Path(temporary) / "verified.bak"
            backup.write_bytes(b"safe fixture")
            with patch("kiddos_manager.library.os.name", "nt"), \
                    patch("kiddos_manager.library.os.fsync") as flush, \
                    patch("kiddos_manager.library.os.open") as open_directory:
                Library._sync_backup(backup)
            flush.assert_called_once()
            open_directory.assert_not_called()

    def test_v2_upgrade_keeps_items_and_creates_reusable_artwork_caches(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary) / "library"
            root.mkdir()
            database = sqlite3.connect(root / "library.sqlite3")
            database.executescript("""
                CREATE TABLE item(id INTEGER PRIMARY KEY, kind TEXT NOT NULL, title TEXT NOT NULL,
                                  source TEXT, artwork TEXT, artwork_name TEXT);
                INSERT INTO item(id,kind,title,source) VALUES (7,'track','Song','/network/Music/Song.flac');
                PRAGMA user_version=2;
            """)
            database.commit()
            database.close()

            library = Library(root)

            row = library.item(7)
            self.assertEqual(row["source"], "/network/Music/Song.flac")
            self.assertIsNone(row["album_mbid"])
            self.assertEqual(library.rows("PRAGMA user_version")[0][0], 3)
            self.assertTrue(list(root.glob("library.sqlite3.pre-v3-*.bak")))
            connection = sqlite3.connect(library.db)
            try:
                self.assertTrue(library._has_table(connection, "artwork_cache"))
                self.assertTrue(library._has_table(connection, "acquired_art"))
            finally:
                connection.close()

    def make_v1(self, root, *, empty=False):
        db_path = root / "library.sqlite3"
        db = sqlite3.connect(db_path)
        db.executescript(V1_SCHEMA)
        if not empty:
            reserved = str(uuid4())
            accepted = {"nes/Example.nes": "a" * 64}
            body = {"tx": "pending-blue", "identity": reserved, "previous": {},
                    "desired": {}, "changes": {}, "sources": {}}
            db.execute("INSERT INTO item(id,kind,title,status) VALUES (1,'game','Example','candidate')")
            db.executemany("INSERT INTO collection(device,item) VALUES (?,1)",
                           [("Blue",), ("Purple",), ("Green",)])
            db.execute("INSERT INTO card(device,identity,volume,accepted_manifest) VALUES (?,?,?,?)",
                       ("Blue", reserved, "linux:reserved-blue", json.dumps(accepted)))
            db.execute("INSERT INTO sync_transaction(device,body) VALUES (?,?)",
                       ("Blue", json.dumps(body, sort_keys=True)))
            db.execute("INSERT INTO sync_intent(tx,name) VALUES ('pending-blue','nes/Example.nes')")
            db.execute("INSERT INTO featured(device,kind,item) VALUES ('Blue','game',1)")
            db.execute("INSERT INTO activity(operation,message) VALUES ('Sync','Recovered journal')")
            db.execute("INSERT INTO preference(key,value) VALUES ('source','/originals')")
            db.commit()
            db.close()
            return reserved, accepted, body
        db.close()
        return None, None, None

    def test_v1_migration_preserves_registration_collection_feature_and_recovery(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary) / "library"
            root.mkdir()
            identity, accepted, body = self.make_v1(root)

            library = Library(root)

            self.assertEqual(library.rows("PRAGMA user_version")[0][0], 3)
            self.assertEqual([row["name"] for row in library.devices()], ["Blue", "Green", "Purple"])
            blue = next(row for row in library.devices() if row["name"] == "Blue")
            UUID(blue["id"])
            self.assertEqual(blue["accent"], "#4685E8")
            self.assertEqual(library.assigned(blue["id"])[0]["title"], "Example")
            self.assertEqual(library.featured_item(blue["id"], "game")["title"], "Example")
            card = library.rows("SELECT * FROM card WHERE device=?", (blue["id"],))[0]
            self.assertEqual(card["identity"], identity)
            self.assertEqual(json.loads(card["accepted_manifest"]), accepted)
            transaction = library.rows("SELECT body FROM sync_transaction WHERE device=?", (blue["id"],))[0]
            self.assertEqual(json.loads(transaction["body"]), body)
            intents = library.rows("SELECT tx,name FROM sync_intent")
            self.assertEqual([tuple(row) for row in intents],
                             [("pending-blue", "nes/Example.nes")])
            self.assertEqual(library.preference("source"), "/originals")
            self.assertEqual(library.rows("PRAGMA foreign_key_check"), [])

            backups = list(root.glob("library.sqlite3.pre-v2-*.bak"))
            self.assertEqual(len(backups), 1)
            backup = sqlite3.connect(backups[0])
            self.assertEqual(backup.execute("PRAGMA integrity_check").fetchone()[0], "ok")
            self.assertEqual(backup.execute("PRAGMA user_version").fetchone()[0], 1)
            backup.close()
            Library(root)
            self.assertEqual(len(list(root.glob("library.sqlite3.pre-v2-*.bak"))), 1)

    def test_empty_legacy_library_stays_empty_and_fresh_library_starts_empty(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            old = root / "old"
            old.mkdir()
            self.make_v1(old, empty=True)
            self.assertEqual(Library(old).devices(), [])
            self.assertEqual(len(list(old.glob("library.sqlite3.pre-v2-*.bak"))), 1)
            fresh = Library(root / "fresh")
            self.assertEqual(fresh.devices(), [])
            self.assertEqual(fresh.rows("PRAGMA user_version")[0][0], 3)

    def test_failed_migration_rolls_back_live_schema_and_keeps_verified_backup(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary) / "library"
            root.mkdir()
            self.make_v1(root)
            db = sqlite3.connect(root / "library.sqlite3")
            db.execute("INSERT INTO collection(device,item) VALUES ('Blue',999)")
            db.commit()
            db.close()

            with self.assertRaises(sqlite3.IntegrityError):
                Library(root)

            original = sqlite3.connect(root / "library.sqlite3")
            self.assertEqual(original.execute("PRAGMA user_version").fetchone()[0], 1)
            self.assertNotIn("managed_device", {row[0] for row in original.execute(
                "SELECT name FROM sqlite_master WHERE type='table'")})
            self.assertIn(("Blue", 999), original.execute(
                "SELECT device,item FROM collection WHERE item=999").fetchall())
            original.close()
            backups = list(root.glob("library.sqlite3.pre-v2-*.bak"))
            self.assertEqual(len(backups), 1)
            backup = sqlite3.connect(backups[0])
            self.assertEqual(backup.execute("PRAGMA integrity_check").fetchone()[0], "ok")
            self.assertEqual(backup.execute("PRAGMA user_version").fetchone()[0], 1)
            backup.close()

    def test_dynamic_profiles_rename_archive_and_feature_without_changing_identity(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            device_ids = [library.create_device(f"Handheld {index}") for index in range(1, 6)]
            self.assertEqual(len(library.devices()), 5)
            source = root / "game.nes"
            source.write_bytes(b"NES\x1a" + bytes(160))
            item, _ = library.import_file("game", source)
            library.assign(device_ids[0], item)
            library.assign(device_ids[1], item)
            library.set_featured(device_ids[0], item)
            before = library.device(device_ids[0])["id"]
            library.update_device(before, name="Avery's handheld", accent="#aa55ff")
            self.assertEqual(library.device(before)["name"], "Avery's handheld")
            self.assertEqual(library.device(before)["accent"], "#AA55FF")
            self.assertEqual(library.featured_item(before, "game")["id"], item)
            self.assertEqual(len(library.assigned(device_ids[1])), 1)
            library.archive_device(before)
            self.assertNotIn(before, [row["id"] for row in library.devices()])
            self.assertEqual(len(library.assigned(before)), 1)
            library.restore_device(before)
            self.assertEqual(library.device(before)["id"], before)
            with self.assertRaisesRegex(ValueError, "already uses"):
                library.create_device("Handheld 2")


if __name__ == "__main__":
    unittest.main()
