from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from threading import Event
from time import perf_counter
from uuid import uuid4
import unittest
from unittest.mock import patch

from kiddos_manager.catalog import WantedFile
from kiddos_manager.errors import OperationCancelled
from kiddos_manager.library import Library, digest
from kiddos_manager.sync import CONTROL, MARKER, SyncEngine, Volume, rename_new


class SynchronizationTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.library = Library(self.root / "library")
        self.device_id = self.library.create_device("Blue")
        self.purple_id = self.library.create_device("Purple")
        self.green_id = self.library.create_device("Green")
        self.card = self.root / "simulated card"
        self.card.mkdir()
        self.volumes = [Volume(self.card, "test-volume", "GAMES")]
        self.engine = self.make_engine()
        self.engine.register(self.device_id, "test-volume")
        self.source = self.root / "source.mp4"
        self.source.write_bytes(b"a" * (1024**2 + 1))
        self.relative = "movies/Test movie.mp4"
        self.target = self.card / self.relative

    def make_engine(self, fault=None, free=None):
        return SyncEngine(self.library, lambda: self.volumes, free=free, fault=fault)

    def wanted(self):
        return {self.relative: WantedFile(self.source, digest(self.source), self.source.stat().st_size)}

    def install(self):
        self.engine.apply(self.engine.preview(self.device_id, self.wanted()))

    def trip(self, point):
        def fault(step):
            if point == step:
                raise OSError(f"injected {point}")
        return fault

    def test_rename_new_moves_without_overwriting_existing_destination(self):
        source = self.root / "source.pending"
        target = self.root / "target"
        source.write_bytes(b"new identity")
        target.write_bytes(b"existing identity")
        with self.assertRaises(FileExistsError):
            rename_new(source, target)
        self.assertEqual(source.read_bytes(), b"new identity")
        self.assertEqual(target.read_bytes(), b"existing identity")

        target.unlink()
        rename_new(source, target)
        self.assertFalse(source.exists())
        self.assertEqual(target.read_bytes(), b"new identity")

    def test_add_repeat_replace_and_remove(self):
        self.install()
        self.assertEqual(digest(self.target), digest(self.source))
        unchanged = self.engine.preview(self.device_id, self.wanted())
        self.assertEqual(unchanged.unchanged, [self.relative])
        self.engine.apply(unchanged)
        self.source.write_bytes(b"changed")
        self.install()
        self.assertEqual(self.target.read_bytes(), b"changed")
        unrelated = self.target.with_suffix(".srm")
        unrelated.write_bytes(b"save")
        unknown = self.target.with_name("Unmanaged.mp4")
        unknown.write_bytes(b"outside ownership")
        plan = self.engine.preview(self.device_id, {})
        self.assertEqual(plan.removals, [self.relative])
        self.engine.apply(plan)
        self.assertFalse(self.target.exists())
        self.assertEqual(unrelated.read_bytes(), b"save")
        self.assertEqual(unknown.read_bytes(), b"outside ownership")

    def test_missing_managed_target_is_repaired(self):
        self.install()
        self.target.unlink()
        self.install()
        self.assertEqual(digest(self.target), digest(self.source))

    def test_wrong_volume_clone_missing_capacity_and_traversal(self):
        with self.assertRaisesRegex(ValueError, "does not belong"):
            self.engine.preview(self.device_id, self.wanted(), "unknown")
        no_space = self.make_engine(free=lambda root: 0)
        with self.assertRaisesRegex(ValueError, "Insufficient"):
            no_space.apply(no_space.preview(self.device_id, self.wanted()))
        clone = self.root / "clone"
        (clone / CONTROL).mkdir(parents=True)
        (clone / MARKER).write_bytes((self.card / MARKER).read_bytes())
        self.volumes.append(Volume(clone, "other", "clone"))
        with self.assertRaisesRegex(ValueError, "duplicated"):
            self.engine.preview(self.device_id, self.wanted())
        self.volumes.pop()
        with self.assertRaisesRegex(ValueError, "Unsafe"):
            self.engine.preview(self.device_id, {"movies/../test.mp4": self.wanted()[self.relative]})
        plan = self.engine.preview(self.device_id, self.wanted())
        self.volumes.clear()
        with self.assertRaisesRegex(ValueError, "unavailable"):
            self.engine.apply(plan)
        self.assertIsNone(self.engine.pending(self.device_id))

    def test_unowned_even_if_identical_and_modified_owned_preserved(self):
        self.target.parent.mkdir()
        self.target.write_bytes(self.source.read_bytes())
        with self.assertRaisesRegex(ValueError, "Unowned"):
            self.engine.preview(self.device_id, self.wanted())
        self.target.unlink()
        self.install()
        self.target.write_bytes(b"user replacement")
        with self.assertRaisesRegex(ValueError, "modified"):
            self.engine.preview(self.device_id, {})
        self.assertEqual(self.target.read_bytes(), b"user replacement")

    def test_partial_and_checksum_mismatch(self):
        engine = self.make_engine(fault=self.trip("chunk"))
        with self.assertRaisesRegex(OSError, "injected"):
            engine.apply(engine.preview(self.device_id, self.wanted()))
        self.assertFalse(self.target.exists())
        self.assertIsNotNone(self.engine.pending(self.device_id))
        self.engine.resume(self.device_id)
        self.assertEqual(digest(self.target), digest(self.source))
        self.source.write_bytes(b"new")
        wanted = {self.relative: WantedFile(self.source, sha256(b"bad").hexdigest(), 3)}
        with self.assertRaisesRegex(ValueError, "checksum mismatch"):
            self.engine.apply(self.engine.preview(self.device_id, wanted))
        self.assertNotEqual(self.target.read_bytes(), b"new")

    def test_recover_after_each_publish_boundary(self):
        self.install()
        for boundary in ("staged", "old_moved", "published", "manifest_written", "receipt_written"):
            with self.subTest(boundary=boundary):
                self.source.write_bytes(boundary.encode())
                engine = self.make_engine(fault=self.trip(boundary))
                with self.assertRaisesRegex(OSError, "injected"):
                    engine.apply(engine.preview(self.device_id, self.wanted()))
                self.engine.resume(self.device_id)
                self.assertIsNone(self.engine.pending(self.device_id))
                self.assertEqual(digest(self.target), digest(self.source))

    def test_destination_appearing_during_transfer_is_never_claimed(self):
        def inject(step):
            if step == "staged":
                self.target.parent.mkdir()
                self.target.write_bytes(self.source.read_bytes())
        engine = self.make_engine(fault=inject)
        with self.assertRaisesRegex(ValueError, "Unowned"):
            engine.apply(engine.preview(self.device_id, self.wanted()))
        self.assertEqual(self.target.read_bytes(), self.source.read_bytes())
        self.assertIsNotNone(self.engine.pending(self.device_id))
        self.assertEqual(self.library.rows("SELECT accepted_manifest FROM card")[0][0], "{}")

    def test_loss_after_staging_preserves_pending_and_retries(self):
        def disconnect(step):
            if step == "staged":
                self.volumes.clear()
        engine = self.make_engine(fault=disconnect)
        with self.assertRaisesRegex(ValueError, "unavailable"):
            engine.apply(engine.preview(self.device_id, self.wanted()))
        self.assertFalse(self.target.exists())
        self.volumes.append(Volume(self.card, "test-volume", "GAMES"))
        self.engine.resume(self.device_id)
        self.assertEqual(digest(self.target), digest(self.source))

    def test_discard_only_unpublished_staging(self):
        engine = self.make_engine(fault=self.trip("chunk"))
        with self.assertRaisesRegex(OSError, "injected"):
            engine.apply(engine.preview(self.device_id, self.wanted()))
        self.engine.discard_staging(self.device_id)
        self.assertIsNone(self.engine.pending(self.device_id))
        self.assertFalse(self.target.exists())
        self.assertEqual(list((self.card / CONTROL).glob("*/")), [])
        self.install()
        engine = self.make_engine(fault=self.trip("old_moved"))
        self.source.write_bytes(b"new")
        with self.assertRaisesRegex(OSError, "injected"):
            engine.apply(engine.preview(self.device_id, self.wanted()))
        with self.assertRaisesRegex(ValueError, "began publishing"):
            self.engine.discard_staging(self.device_id)
        self.engine.resume(self.device_id)
        self.assertEqual(self.target.read_bytes(), b"new")

    def test_registration_resumes_after_marker_failure(self):
        other = self.root / "pending card"
        other.mkdir()
        self.volumes.append(Volume(other, "pending-volume", "GAMES"))
        with patch("kiddos_manager.sync.write_json", side_effect=OSError("injected")):
            with self.assertRaisesRegex(OSError, "injected"):
                self.engine.register(self.purple_id, "pending-volume")
        with self.assertRaisesRegex(ValueError, "reserved"):
            self.engine.register(self.green_id, "pending-volume")
        identity = self.engine.register(self.purple_id, "pending-volume")
        self.assertEqual(self.engine.resolve(self.purple_id)[1]["identity"], identity)

    def test_registration_recovers_reserved_identity_with_empty_control_directory(self):
        recovery_library = Library(self.root / "recovery-library")
        device_id = recovery_library.create_device("Blue")
        card = self.root / "failed Blue registration card"
        card.mkdir()
        token = "failed-blue-volume"
        volume = Volume(card, token, "GAMES")
        reservation = card / CONTROL
        reservation.mkdir()
        identity = str(uuid4())
        recovery_library.execute(
            "INSERT INTO card(device,identity,volume) VALUES (?,?,?)",
            (device_id, identity, token),
        )
        engine = SyncEngine(recovery_library, lambda: [volume])

        self.assertEqual(list(reservation.iterdir()), [])
        self.assertEqual(engine.register(device_id, token), identity)
        self.assertEqual(recovery_library.rows(
            "SELECT identity,accepted_manifest FROM card WHERE device=?", (device_id,)
        )[0]["identity"], identity)
        self.assertEqual(recovery_library.rows(
            "SELECT identity,accepted_manifest FROM card WHERE device=?", (device_id,)
        )[0]["accepted_manifest"], "{}")
        self.assertEqual(engine.resolve(device_id)[1]["identity"], identity)
        self.assertEqual({path.name for path in reservation.iterdir()}, {"identity.json"})

    def test_explicit_card_replacement_keeps_old_registration_and_collection(self):
        game = self.root / "shared game.nes"
        game.write_bytes(b"NES\x1a" + bytes(160))
        item, _ = self.library.import_file("game", game)
        self.library.assign(self.device_id, item)
        old = self.library.rows("SELECT * FROM card WHERE device=?", (self.device_id,))[0]
        replacement = self.root / "replacement card"
        replacement.mkdir()
        self.volumes.append(Volume(replacement, "replacement-volume", "GAMES"))

        new_identity = self.engine.replace_card(self.device_id, "replacement-volume")

        active = self.library.rows("SELECT * FROM card WHERE device=?", (self.device_id,))[0]
        archived = self.library.rows("SELECT * FROM card_history WHERE device=?", (self.device_id,))[0]
        self.assertEqual(active["volume"], "replacement-volume")
        self.assertNotEqual(active["identity"], old["identity"])
        self.assertEqual(new_identity, active["identity"])
        self.assertEqual(archived["identity"], old["identity"])
        self.assertEqual(archived["accepted_manifest"], old["accepted_manifest"])
        self.assertEqual([row["id"] for row in self.library.assigned(self.device_id)], [item])
        self.assertTrue((self.card / MARKER).is_file())

    def test_replacement_is_blocked_when_transfer_needs_recovery(self):
        pending = {"tx": "pending", "identity": self.engine.resolve(self.device_id)[1]["identity"],
                   "previous": {}, "desired": {}, "changes": {}, "sources": {}}
        self.library.execute("INSERT INTO sync_transaction(device,body) VALUES (?,?)",
                             (self.device_id, json.dumps(pending)))
        replacement = self.root / "replacement card"
        replacement.mkdir()
        self.volumes.append(Volume(replacement, "replacement-volume", "GAMES"))
        with self.assertRaisesRegex(ValueError, "pending transfer"):
            self.engine.replace_card(self.device_id, "replacement-volume")
        self.assertEqual(self.library.rows("SELECT volume FROM card WHERE device=?",
                                           (self.device_id,))[0]["volume"], "test-volume")

    def test_sync_cancellation_keeps_a_recoverable_transaction(self):
        cancellation = Event()

        def cancel_after_first_chunk(step):
            if step == "chunk":
                cancellation.set()

        cancellable = SyncEngine(self.library, lambda: self.volumes, cancelled=cancellation.is_set,
                                 fault=cancel_after_first_chunk)
        with self.assertRaises(OperationCancelled):
            cancellable.apply(cancellable.preview(self.device_id, self.wanted()))
        self.assertIsNotNone(self.engine.pending(self.device_id))
        self.assertFalse(self.target.exists())
        cancellation.clear()
        self.engine.resume(self.device_id)
        self.assertEqual(digest(self.target), digest(self.source))

    def test_recover_stale_journal_scratch_and_reject_long_names(self):
        engine = self.make_engine(fault=self.trip("staged"))
        with self.assertRaisesRegex(OSError, "injected"):
            engine.apply(engine.preview(self.device_id, self.wanted()))
        body = engine.pending(self.device_id)
        scratch = self.card / CONTROL / body["tx"] / ".journal.json.pending"
        scratch.write_bytes(b"partial metadata")
        self.engine.resume(self.device_id)
        self.assertFalse(scratch.exists())
        key = f'music/{"a" * 115}/{"b" * 118}.mp3'
        with self.assertRaisesRegex(ValueError, "too long"):
            self.engine.preview(self.device_id, {key: self.wanted()[self.relative]})

    @unittest.skipUnless(os.name == "nt", "Windows junctions")
    def test_windows_reparse_directory_is_rejected(self):
        import _winapi
        outside = self.root / "outside"
        outside.mkdir()
        _winapi.CreateJunction(str(outside), str(self.target.parent))
        with self.assertRaisesRegex(ValueError, "Unsafe destination directory"):
            self.engine.preview(self.device_id, self.wanted())
        self.assertEqual(list(outside.iterdir()), [])

    @unittest.skipUnless(os.environ.get("KIDDOS_TEST_LARGE") == "1", "Opt-in 4 GiB transfer")
    def test_copy_larger_than_four_gib(self):
        if shutil.disk_usage(self.root).free < 12 * 1024**3:
            self.skipTest("Insufficient local disposable space")
        size = 4 * 1024**3 + 65536
        with self.source.open("wb") as stream:
            stream.seek(size - 1)
            stream.write(b"\xff")
        wanted = self.wanted()
        start = perf_counter()
        self.engine.apply(self.engine.preview(self.device_id, wanted))
        self.assertEqual(self.target.stat().st_size, size)
        self.assertEqual(digest(self.target), wanted[self.relative].checksum)
        print(f"\nSynthetic {size:,} byte transfer and independent hash: {perf_counter() - start:.2f}s")
