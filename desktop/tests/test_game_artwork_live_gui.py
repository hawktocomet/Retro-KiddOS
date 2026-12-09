"""Opt-in live Qt acceptance for Games artwork.

These tests make real read-only provider requests but use synthetic ROM content
and a disposable library. The owner-collection test is separately opt-in and
only reads files from the explicitly supplied ROM directory.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import json
import os
import shutil
import unittest
import zipfile
from urllib.parse import urlparse
from unittest.mock import patch

from PySide6.QtCore import QTimer, Qt
from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication, QDialog, QDialogButtonBox

from kiddos_manager.artwork_providers import ArtworkProviders, _SameHostRedirect
from kiddos_manager.library import Library, digest
from kiddos_manager.prepare import Processor
from kiddos_manager.sync import Volume
from kiddos_manager.ui import MainWindow


class NoCredentials:
    """Keep live acceptance independent of the user's operating-system keyring."""
    def get(self, _key):
        return None


class RecordingOpener:
    def __init__(self, delegate):
        self.delegate = delegate
        self.calls = []

    def open(self, request, timeout):
        self.calls.append((urlparse(request.full_url).hostname or "", request.full_url))
        return self.delegate.open(request, timeout=timeout)


class OfflineOpener:
    def open(self, request, timeout):
        raise AssertionError("A local gamelist artwork import attempted network access")


def acceptance_enabled():
    return os.environ.get("KIDDOS_LIVE_GAME_ARTWORK") == "1"


@unittest.skipUnless(acceptance_enabled(),
                     "set KIDDOS_LIVE_GAME_ARTWORK=1 for live provider and Qt acceptance")
class LiveGameArtworkQtAcceptance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        scratch = Path(os.environ.get("KIDDOS_ACCEPTANCE_SCRATCH", "build/games-artwork-final-acceptance"))
        scratch.mkdir(parents=True, exist_ok=True)
        self.temporary = TemporaryDirectory(prefix="live-games-", dir=scratch.resolve())
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.library = Library(self.root / "library")
        self.device = self.library.create_device("Disposable artwork test handheld")
        self.card = self.root / "synthetic-card"
        self.card.mkdir()
        self.volume = Volume(self.card, "artwork-live-test", "Synthetic GAMES")
        self.window = self.make_window(self.library)
        self.window.show()
        self.window.volume_timer.stop()
        self.app.processEvents()
        self.window.navigate("Shared Library")
        self.window.category.setCurrentIndex(self.window.category.findData("game"))
        self.results = []
        self.addCleanup(self.close_window)

    def make_window(self, library):
        window = MainWindow(library, Processor(shutil.which("ffmpeg")),
                            enumerate_volumes=lambda: [self.volume])
        provider = ArtworkProviders(credential_store=NoCredentials())
        self.recorder = RecordingOpener(provider.direct)
        provider.direct = self.recorder
        window.artwork_providers = provider
        return window

    def close_window(self):
        if not getattr(self, "window", None):
            return
        self._allow_artwork_dialog_response = False
        self.window.cancel_event.set()
        modal = self.app.activeModalWidget()
        if isinstance(modal, QDialog):
            modal.reject()
        self.window.close()
        self.window.pool.shutdown(wait=True)
        self.window.volume_pool.shutdown(wait=True)
        self.app.processEvents()
        self.window = None

    def tearDown(self):
        self.close_window()

    def wait_for_idle(self, timeout=90):
        deadline = monotonic() + timeout
        while monotonic() < deadline:
            self.app.processEvents()
            if not self.window.busy and not getattr(self.window, "inventory_running", False):
                self.app.processEvents()
                return
            sleep(0.005)
        self.fail("Qt artwork import did not finish")

    def schedule_artwork_dialog_response(self, *, manual_query=None, expected_title=None,
                                         screenshot_name=None, reject_empty=True):
        """Answer modal prompts from a timer inside Qt's nested QDialog loop."""
        state = {"submitted": False, "selected": "", "status": "", "error": "", "done": False}
        deadline = monotonic() + 110

        def respond():
            if not self._allow_artwork_dialog_response or not self.window:
                return
            dialog = self.app.activeModalWidget()
            if not isinstance(dialog, QDialog) or dialog.windowTitle() != "Find artwork":
                if not self.window.busy:
                    state["done"] = True
                    return
                if monotonic() < deadline:
                    QTimer.singleShot(10, respond)
                else:
                    state["error"] = "Timed out waiting for an artwork choice dialog."
                    state["done"] = True
                return
            if manual_query and not state["submitted"]:
                state["submitted"] = True
                dialog.search_edit.setText(manual_query)
                dialog.search_button.click()
                QTimer.singleShot(10, respond)
                return
            if dialog.results.count() == 0:
                state["status"] = dialog.status.text()
                if reject_empty:
                    dialog.reject()
                    state["done"] = True
                return
            selected = 0
            if expected_title:
                selected = next((index for index in range(dialog.results.count())
                                 if expected_title.casefold() in
                                 dialog.results.item(index).text().casefold()), -1)
                if selected < 0:
                    state["error"] = f"Expected title {expected_title!r} was absent from the results."
                    dialog.reject()
                    state["done"] = True
                    return
            dialog.results.setCurrentRow(selected)
            preview = dialog.preview.pixmap()
            if preview is None or preview.isNull():
                state["error"] = "The actual Qt result preview did not render."
                dialog.reject()
                state["done"] = True
                return
            if screenshot_name:
                directory = Path(os.environ.get("KIDDOS_GAME_ARTWORK_EVIDENCE_DIR",
                                               "build/games-artwork-final-acceptance/screenshots"))
                directory.mkdir(parents=True, exist_ok=True)
                if not dialog.grab().save(str(directory / screenshot_name)):
                    state["error"] = "Could not save the artwork review screenshot."
                    dialog.reject()
                    state["done"] = True
                    return
            state["selected"] = dialog.matches[selected].title
            dialog.use_button.click()
            state["done"] = True

        self._allow_artwork_dialog_response = True
        QTimer.singleShot(0, respond)
        return state

    def select_item(self, item_id):
        for index in range(self.window.media.count()):
            entry = self.window.media.item(index)
            if entry.data(Qt.ItemDataRole.UserRole) == item_id:
                self.window.media.setCurrentRow(index)
                self.app.processEvents()
                return
        self.fail(f"Imported test game {item_id} is missing from the library view")

    def assign_item(self, item_id):
        self.select_item(item_id)

        def accept_assignment():
            dialog = self.app.activeModalWidget()
            if not isinstance(dialog, QDialog) or dialog.windowTitle() != "Choose handhelds":
                QTimer.singleShot(5, accept_assignment)
                return
            self.assertEqual(dialog.devices.count(), 1)
            dialog.devices.item(0).setCheckState(Qt.CheckState.Checked)
            dialog.findChild(QDialogButtonBox).button(
                QDialogButtonBox.StandardButton.Save).click()

        QTimer.singleShot(0, accept_assignment)
        self.window.assign_button.click()
        self.app.processEvents()
        self.assertIn(item_id, [row["id"] for row in self.library.assigned(self.device)])

    def import_game(self, path, *, expected_title=None, manual_query=None,
                    dialog_screenshot=None, window_screenshot=None):
        before = digest(path)
        response = self.schedule_artwork_dialog_response(
            manual_query=manual_query, expected_title=expected_title,
            screenshot_name=dialog_screenshot)
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames", return_value=([str(path)], "")):
            self.window.import_files_button.click()
        self.wait_for_idle()
        item = next(row for row in self.library.items("game") if row["source"] == str(path.resolve()))
        if path.suffix.casefold() in {".zip", ".7z"}:
            self._allow_artwork_dialog_response = False
            self.wait_for_idle()
            self.select_item(item["id"])
            response = self.schedule_artwork_dialog_response(expected_title=expected_title,
                                                             screenshot_name=dialog_screenshot)
            with patch("kiddos_manager.ui.QInputDialog.getItem", return_value=("arcade", True)):
                self.window.review_game_button.click()
            self.wait_for_idle()
            item = self.library.item(item["id"])
        self.assertFalse(response["error"], response["error"])
        if manual_query:
            self.assertTrue(response["submitted"], "Manual search terms were not submitted in the Qt dialog")
        chosen_title = response["selected"] or "automatic exact match"
        item = self.library.item(item["id"])
        self.assertTrue(item["artwork"], f"No artwork saved for {path.name}")
        image_path = self.library.art / item["artwork"]
        self.assertTrue(image_path.is_file())
        image = QImage(str(image_path))
        self.assertFalse(image.isNull(), f"Qt could not decode selected artwork for {path.name}")
        self.assertEqual(digest(path), before, f"The selected ROM source changed: {path.name}")
        self.assign_item(item["id"])
        self.select_item(item["id"])
        self.assertFalse(self.window.art.pixmap().isNull(), "Library detail pane did not render selected artwork")
        if window_screenshot:
            directory = Path(os.environ.get("KIDDOS_GAME_ARTWORK_EVIDENCE_DIR",
                                           "build/games-artwork-final-acceptance/screenshots"))
            directory.mkdir(parents=True, exist_ok=True)
            self.assertTrue(self.window.grab().save(str(directory / window_screenshot)))
        self.results.append({
            "source_filename": path.name,
            "platform": item["platform"],
            "selected_title": chosen_title if chosen_title != "automatic exact match" else item["title"],
            "provider": item["artwork_name"],
            "image_bytes_saved_and_qt_decoded": True,
            "assigned_to_disposable_device": True,
            "source_unchanged": True,
            "manual_review": bool(manual_query or response["selected"]),
        })
        return item

    @staticmethod
    def synthetic_header(platform):
        """Construct fictional header bytes only; no commercial ROM content."""
        if platform == "nes":
            return b"NES\x1a" + bytes(1020)
        if platform in {"gb", "gbc"}:
            header = bytearray(0x150)
            header[0x104:0x114] = bytes.fromhex("CEED6666CC0D000B03730083000C000D")
            if platform == "gbc":
                header[0x143] = 0x80
            header[0x14D] = (-sum(header[0x134:0x14D]) - 25) & 255
            return bytes(header)
        if platform == "gba":
            header = bytearray(0xC0)
            header[4:20] = bytes.fromhex("24FFAE51699AA2213D84820A84E409AD")
            header[0xB2] = 0x96
            header[0xBD] = (-sum(header[0xA0:0xBD]) - 0x19) & 255
            return bytes(header)
        if platform == "genesis":
            header = bytearray(0x200)
            header[0x100:0x104] = b"SEGA"
            return bytes(header)
        if platform in {"ngp", "ngpc"}:
            header = bytearray(0x40)
            header[:16] = b"COPYRIGHT BY SNK"
            header[0x23] = 0x10 if platform == "ngpc" else 0
            return bytes(header)
        return b"Synthetic SNES fixture. No game data.\n"

    def write_console_fixture(self, folder, platform, filename):
        path = folder / filename
        path.write_bytes(self.synthetic_header(platform))
        return path

    def write_arcade_fixture(self, folder, shortname):
        path = folder / f"{shortname}.zip"
        with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as archive:
            archive.writestr(f"{shortname}.bin", b"synthetic arcade placeholder only")
        return path

    def test_live_qt_import_review_cache_restart_and_assignment_across_all_nine_systems(self):
        source = self.root / "synthetic-roms"
        source.mkdir()
        cartridge_cases = [
            ("gb", "Bubble Bobble.gb", "Bubble Bobble", "bubble-bobble-gb.png"),
            ("gb", "BurgerTime Deluxe.gb", "BurgerTime Deluxe", None),
            ("gb", "Catrap.gb", "Catrap", None),
            ("gb", "Tetris.gb", "Tetris", None),
            ("gbc", "Microsoft Entertainment Pack.gbc", "The Best of Entertainment Pack",
             "manual-game-title-search.png"),
            ("gbc", "The Legend of Zelda - Link's Awakening DX (USA, Europe) (SGB Enhanced) (GB Compatible).gbc",
             "Link's Awakening DX", None),
            ("gba", "Metroid Fusion (USA) (Rev 1).gba", "Metroid Fusion", None),
            ("nes", "Super Mario Bros. (World) [v1.2].nes", "Super Mario Bros", None),
            ("snes", "Super Metroid (Japan, USA) (En,Ja).sfc", "Super Metroid", None),
            ("genesis", "Sonic The Hedgehog (USA, Europe) (Rev A).md", "Sonic The Hedgehog", None),
            ("ngp", "Samurai Shodown! - Pocket Fighting Series (Japan, Europe) (En,Ja).ngp",
             "Samurai Shodown", None),
            ("ngpc", "Sonic The Hedgehog - Pocket Adventure (World).ngc", "Sonic The Hedgehog", None),
        ]
        imported = []
        for platform, filename, expected, screenshot in cartridge_cases:
            path = self.write_console_fixture(source, platform, filename)
            item = self.import_game(path, expected_title=expected,
                                    manual_query=("Microsoft Entertainment Pack" if platform == "gbc"
                                                  and "Microsoft" in filename else None),
                                    dialog_screenshot=screenshot,
                                    window_screenshot=("bubble-bobble-library-result.png"
                                                       if filename == "Bubble Bobble.gb" else None))
            self.assertEqual(item["platform"], platform)
            self.assertEqual(item["artwork_name"], "Libretro thumbnails")
            imported.append(item["id"])

        # All nine exact arcade imports use synthetic ZIP payloads; no ROM set
        # is supplied to ArcadeDB, only the short name in the documented query.
        arcade_cases = ("1941", "dino", "dkong", "ffight", "galaga", "mshvsf", "bublbobl")
        for shortname in arcade_cases:
            item = self.import_game(self.write_arcade_fixture(source, shortname),
                                    expected_title=None)
            self.assertEqual(item["platform"], "arcade")
            self.assertEqual(item["artwork_name"], "ArcadeDB")
            imported.append(item["id"])

        self.assertEqual(len(self.library.assigned(self.device)), len(imported))
        self.assertEqual(len(imported), len(cartridge_cases) + len(arcade_cases))
        self.assertTrue(any(host == "api.github.com" for host, _ in self.recorder.calls))
        self.assertTrue(any(host == "raw.githubusercontent.com" for host, _ in self.recorder.calls))
        self.assertTrue(any(host == "adb.arcadeitalia.net" for host, _ in self.recorder.calls))

        # Restart against the same disposable DB using a new provider instance.
        first = self.library.item(imported[0])
        original_artwork = first["artwork"]
        self.close_window()
        self.library = Library(self.root / "library")
        self.window = self.make_window(self.library)
        self.window.show()
        self.window.volume_timer.stop()
        self.app.processEvents()
        self.window.navigate("Shared Library")
        self.window.category.setCurrentIndex(self.window.category.findData("game"))
        self.select_item(first["id"])
        persisted = self.library.item(first["id"])
        self.assertEqual(persisted["artwork"], original_artwork)
        self.assertIn(first["id"], [row["id"] for row in self.library.assigned(self.device)])
        cached_provider = self.window.artwork_providers
        cached = cached_provider.search(self.library, first["id"], "game", allow_existing=True)
        self.assertTrue(cached)
        api_calls_before = sum(host == "api.github.com" for host, _ in self.recorder.calls)
        self.assertTrue(cached_provider.apply(self.library, first["id"], cached[0], replace=True))
        api_calls_after = sum(host == "api.github.com" for host, _ in self.recorder.calls)
        self.assertEqual(api_calls_after, api_calls_before, "warm cached index made a live index request")
        report_dir = Path(os.environ.get("KIDDOS_GAME_ARTWORK_EVIDENCE_DIR",
                                        "build/games-artwork-final-acceptance/screenshots"))
        report_dir.mkdir(parents=True, exist_ok=True)
        self.assertTrue(self.window.grab().save(str(report_dir / "restarted-persisted-game-artwork.png")))
        (report_dir / "live-game-artwork-results.json").write_text(
            json.dumps(self.results, ensure_ascii=False, indent=2), encoding="utf-8")

    @unittest.skipUnless(os.environ.get("KIDDOS_OWNER_NAS_GAMES") == "1",
                         "set KIDDOS_OWNER_NAS_GAMES=1 for read-only local gamelist acceptance")
    def test_owner_existing_gamelist_artwork_is_found_without_network(self):
        root = Path(os.environ["KIDDOS_OWNER_NAS_ROM_DIR"])
        source = root / "gb"
        self.assertTrue(source.is_dir())
        self.window.artwork_providers.direct = OfflineOpener()
        cases = (("Bubble Bobble.gb", "Bubble Bobble"), ("Tetris.gb", "Tetris"))
        for filename, title in cases:
            path = source / filename
            self.assertTrue(path.is_file(), f"Authorized read-only fixture is unavailable: {filename}")
            item = self.import_game(path, expected_title=title,
                                    window_screenshot=("owner-gamelist-example.png"
                                                       if filename == "Bubble Bobble.gb" else None))
            self.assertEqual(item["artwork_name"], "Local gamelist.xml")
        self.assertEqual(len(self.library.assigned(self.device)), len(cases))


    def test_provider_failure_and_no_match_remain_visible_and_cancellable(self):
        source = self.root / "synthetic-roms"
        source.mkdir()
        path = self.write_console_fixture(source, "gb", "No Such KiddOS Game.gb")
        from urllib.error import URLError
        class FailedNetworkOpener:
            def open(self, request, timeout):
                raise URLError("offline")

        self.window.artwork_providers.direct = FailedNetworkOpener()
        failed_response = self.schedule_artwork_dialog_response()
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames",
                   return_value=([str(path)], "")):
            self.window.import_files_button.click()
        self.wait_for_idle()
        self.assertIn("unavailable", failed_response["status"].casefold())
        item = self.library.items("game")[0]
        self.assertFalse(item["artwork"])
        self.assertEqual(digest(path), item["fingerprint"])

        # A provider can be online and return no title candidate. This still
        # stays in the Qt dialog with an explicit zero-result state.
        second = self.write_console_fixture(source, "gb", "No Artwork Match.gb")
        provider = self.window.artwork_providers
        no_match_response = self.schedule_artwork_dialog_response()
        with patch.object(provider, "_libretro_index", return_value=(
                ["Named_Boxarts/An Entirely Different Game (USA).png"], False)):
            with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames",
                       return_value=([str(second)], "")):
                self.window.import_files_button.click()
            self.wait_for_idle()
        self.assertIn("No verified", no_match_response["status"])
