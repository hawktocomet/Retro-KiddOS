"""Opt-in live provider and real Qt artwork acceptance.

Use only synthetic item metadata. The script creates a disposable library,
downloads provider artwork into it, drives the actual selection dialogs, and
leaves screenshots outside the repository's tracked source tree.
"""
from datetime import datetime
from pathlib import Path
import time
from tempfile import TemporaryDirectory
from urllib.error import HTTPError
from urllib.request import Request, build_opener

from PySide6.QtCore import QTimer
from PySide6.QtGui import QImageReader, QPixmap
from PySide6.QtWidgets import QApplication, QPushButton

from kiddos_manager.artwork_providers import (
    USER_AGENT, ArtworkMatch, ArtworkProviders, _ArchiveRedirect, _SameHostRedirect,
)
from kiddos_manager.library import Library
from kiddos_manager.prepare import Processor
from kiddos_manager.ui import ArtworkMatchDialog, MainWindow


class ResponseTap:
    def __init__(self, response, event):
        self.response = response
        self.event = event
        self.bytes_read = 0

    def __getattr__(self, name):
        return getattr(self.response, name)

    def read(self, size=-1):
        data = self.response.read(size)
        self.bytes_read += len(data)
        return data

    def __enter__(self):
        self.response.__enter__()
        return self

    def __exit__(self, *args):
        try:
            return self.response.__exit__(*args)
        finally:
            self.event["bytes_read"] = self.bytes_read
            print(f"HTTP body read: {self.bytes_read} bytes")


class TracedOpener:
    def __init__(self, opener):
        self.opener = opener
        self.urls = []

    def open(self, request, timeout):
        self.urls.append(request.full_url)
        print(f"HTTP request: {request.full_url}")
        print(f"  User-Agent: {request.get_header('User-agent')}")
        print(f"  Accept: {request.get_header('Accept')}")
        try:
            response = self.opener.open(request, timeout=timeout)
        except HTTPError as error:
            print(f"HTTP response: {error.code} {error.reason}; Location={error.headers.get('Location', '')}")
            raise
        print(f"HTTP response: {getattr(response, 'status', '?')} {response.geturl()}")
        print(f"  Content-Type: {response.headers.get('Content-Type')}")
        print(f"  Content-Length: {response.headers.get('Content-Length')}")
        event = {"url": request.full_url, "final_url": response.geturl(),
                 "status": getattr(response, "status", None),
                 "content_type": response.headers.get("Content-Type")}
        return ResponseTap(response, event)


class TracedSameHostRedirect(_SameHostRedirect):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        print(f"HTTP redirect: {code} {req.full_url} -> {newurl}")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


class TracedArchiveRedirect(_ArchiveRedirect):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        print(f"HTTP redirect: {code} {req.full_url} -> {newurl}")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def verify_preview(app, providers, library, match, screenshot_path):
    path = providers.preview(library, match)
    if not path:
        raise RuntimeError(f"{match.provider} preview failed: {match.preview_error}")
    reader = QImageReader(path)
    reader.setDecideFormatFromContent(True)
    decoded = reader.read()
    if decoded.isNull():
        raise RuntimeError(f"Qt could not decode {match.provider} image: {reader.errorString()}")
    dialog = ArtworkMatchDialog([match])
    dialog.resize(800, 560)
    dialog.show()
    app.processEvents()
    pixmap = dialog.preview.pixmap()
    if pixmap is None or pixmap.isNull():
        raise RuntimeError(f"The actual Qt selection dialog did not render {match.provider} artwork")
    if not dialog.grab().save(str(screenshot_path), "PNG"):
        raise RuntimeError(f"Could not save screenshot {screenshot_path}")
    print(f"Qt decoded {match.provider}: {decoded.width()}x{decoded.height()}")
    print(f"Qt dialog rendered {match.provider}: {pixmap.width()}x{pixmap.height()}")
    print(f"Screenshot: {screenshot_path}")
    dialog.close()
    app.processEvents()


def wait_for_live_choice(app, window, item_id, screenshot_path, chooser):
    state = {"handled": False, "error": None}
    expires = time.monotonic() + 45

    def choose_when_ready():
        if state["handled"] or state["error"]:
            return
        dialog = app.activeModalWidget()
        if dialog and dialog.windowTitle() == "Choose artwork":
            try:
                index = chooser(dialog.matches)
                if not 0 <= index < len(dialog.matches):
                    raise RuntimeError("Live provider result selection was out of range")
                dialog.results.setCurrentRow(index)
                app.processEvents()
                pixmap = dialog.preview.pixmap()
                if pixmap is None or pixmap.isNull():
                    raise RuntimeError("The actual Qt selection dialog showed no decoded artwork preview")
                if not dialog.grab().save(str(screenshot_path), "PNG"):
                    raise RuntimeError(f"Could not save screenshot {screenshot_path}")
                print(f"Live selection dialog: {dialog.matches[index].provider} · "
                      f"{dialog.matches[index].title}")
                print(f"Live selection screenshot: {screenshot_path}")
                buttons = [button for button in dialog.findChildren(QPushButton)
                           if button.text() == "Use selected artwork"]
                if len(buttons) != 1:
                    raise RuntimeError("The actual artwork selection button was not found")
                state["handled"] = True
                buttons[0].click()
                return
            except Exception as error:
                state["error"] = error
                dialog.reject()
                return
        if time.monotonic() >= expires and window.busy:
            state["error"] = TimeoutError(f"Timed out waiting for artwork dialog for item {item_id}")
            return
        QTimer.singleShot(25, choose_when_ready)

    QTimer.singleShot(0, choose_when_ready)
    window.submit("Live artwork acceptance", lambda: window.acquire_artwork(item_id))
    deadline = time.monotonic() + 60
    while window.busy and time.monotonic() < deadline:
        app.processEvents()
        time.sleep(0.005)
    app.processEvents()
    if window.busy:
        raise TimeoutError(f"Artwork operation did not finish for item {item_id}")
    if state["error"]:
        raise state["error"]


def main():
    output = Path("build/ux-acceptance/live-artwork") / datetime.now().strftime("%Y%m%d-%H%M%S")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.mkdir(parents=True, exist_ok=False)
    app = QApplication.instance() or QApplication([])
    with TemporaryDirectory(prefix="live-artwork-library-", dir="build/ux-acceptance") as temporary:
        root = Path(temporary)
        library = Library(root / "library")
        providers = ArtworkProviders(
            opener=TracedOpener(build_opener(TracedSameHostRedirect())),
            archive_opener=TracedOpener(build_opener(TracedArchiveRedirect())))

        rom_dir = root / "rom"
        rom_dir.mkdir()
        rom = rom_dir / "Super Mario Bros. (1985-09-13)(Nintendo)(JP-US).nes"
        rom.write_bytes(b"NES\x1a" + bytes(64))
        game, _ = library.import_file("game", rom)
        library.execute("UPDATE item SET platform='nes' WHERE id=?", (game,))

        movie_dir = root / "movie"
        movie_dir.mkdir()
        movie_path = movie_dir / "Metropolis (1927).mp4"
        movie_path.write_bytes(b"synthetic metadata-only source")
        movie, _ = library.import_file("movie", movie_path)

        music_dir = root / "music"
        music_dir.mkdir()
        track_path = music_dir / "Abbey Road metadata-only.mp3"
        track_path.write_bytes(b"synthetic metadata-only source")
        track, _ = library.import_file("track", track_path)
        library.execute("UPDATE item SET album=?,artist=?,album_mbid=? WHERE id=?",
                        ("Abbey Road", "The Beatles", "ed787f95-6668-4767-889c-0e4a720c739f", track))

        season = library.container("season", "Friends Season 01", [], "Friends", 1)
        identifiers = {"game": game, "movie": movie, "track": track, "season": season}
        selected = {}
        for kind, item_id in identifiers.items():
            print(f"\n=== Live {kind} provider search ===")
            matches = providers.search(library, item_id, kind)
            if not matches:
                raise RuntimeError(f"No live {kind} artwork results were returned")
            if kind == "season":
                match = next((entry for entry in matches if "1994" in entry.subtitle), matches[0])
            elif kind == "movie":
                match = next((entry for entry in matches
                              if "metropolis" in entry.title.casefold()
                              and "poster" in entry.title.casefold()), matches[0])
            else:
                match = matches[0]
            selected[kind] = match
            if kind == "movie":
                # Reproduce the original Openverse request failure against the
                # same live result, then confirm the wildcard request succeeds.
                old_request = Request(match.preview_url or match.image_url, headers={
                    "User-Agent": USER_AGENT, "Accept": "image/*"})
                try:
                    with providers.direct.open(old_request, timeout=15) as response:
                        response.read(1)
                except HTTPError as error:
                    detail = error.read(512).decode("utf-8", "replace")
                    print(f"Legacy Openverse Accept:image/* response: HTTP {error.code}; {detail}")
                    if error.code != 406 or "Accept header" not in detail:
                        raise RuntimeError(f"Unexpected legacy Openverse failure: HTTP {error.code}")
                else:
                    raise RuntimeError("The old Openverse Accept:image/* failure did not reproduce")
            screenshot = output / f"{kind}-live-artwork-dialog.png"
            verify_preview(app, providers, library, match, screenshot)

        # Confirm a real provider 404 is converted into usable parent-facing guidance.
        missing_url = "https://static.tvmaze.com/kiddos-acceptance-image-does-not-exist.jpg"
        unavailable = ArtworkMatch("Unavailable sample", "TVmaze", missing_url,
                                   preview_url=missing_url)
        if providers.preview(library, unavailable):
            raise RuntimeError("The deliberately missing live image unexpectedly downloaded")
        if "no longer available" not in unavailable.preview_error.casefold():
            raise RuntimeError(f"Live 404 had no actionable preview message: {unavailable.preview_error}")
        failure_dialog = ArtworkMatchDialog([unavailable])
        failure_dialog.resize(800, 560)
        failure_dialog.show()
        app.processEvents()
        if "no longer available" not in failure_dialog.preview.text().casefold():
            raise RuntimeError("The real provider 404 was not explained in the Qt selection dialog")
        failure_screenshot = output / "provider-error-message.png"
        if not failure_dialog.grab().save(str(failure_screenshot), "PNG"):
            raise RuntimeError("Could not save the provider failure screenshot")
        failure_dialog.close()
        app.processEvents()
        print(f"Live provider failure message: {unavailable.preview_error}")
        print(f"Live provider failure screenshot: {failure_screenshot}")

        window = MainWindow(library, Processor(), enumerate_volumes=lambda: [])
        window.volume_timer.stop()
        window.artwork_providers = providers
        window.show()
        app.processEvents()
        try:
            # Exact game filename and tagged release ID exercise automatic choice.
            for kind in ("game", "track"):
                window.submit("Live artwork acceptance",
                              lambda item_id=identifiers[kind]: window.acquire_artwork(item_id))
                deadline = time.monotonic() + 60
                while window.busy and time.monotonic() < deadline:
                    app.processEvents()
                    time.sleep(0.005)
                if window.busy:
                    raise TimeoutError(f"Live automatic {kind} artwork did not finish")

            # Ambiguous web results use the real selection dialogs and downloads.
            wait_for_live_choice(app, window, movie, output / "movie-selection.png",
                                 lambda matches: next((index for index, value in enumerate(matches)
                                     if "metropolis" in value.title.casefold()
                                     and "poster" in value.title.casefold()), 0))
            wait_for_live_choice(app, window, season, output / "tv-season-selection.png",
                                 lambda matches: next((index for index, value in enumerate(matches)
                                     if "1994" in value.subtitle), 0))
        finally:
            window.close()
            window.volume_pool.shutdown(wait=True)
            app.processEvents()

        reopened = Library(root / "library")
        for kind, item_id in identifiers.items():
            row = reopened.item(item_id)
            if not row["artwork"]:
                raise RuntimeError(f"Live {kind} artwork was not associated with its item")
            image_path = reopened.art / row["artwork"]
            reader = QImageReader(str(image_path))
            image = reader.read()
            if image.isNull():
                raise RuntimeError(f"Persisted live {kind} artwork did not decode: {reader.errorString()}")
            if not reopened.artwork_credits(item=item_id):
                raise RuntimeError(f"Live {kind} attribution was not persisted")
            print(f"Persisted {kind}: {image_path.name} {image.width()}x{image.height()}")

        # Verify a second item reuses the downloaded exact game image without
        # issuing another request for that image URL.
        duplicate_dir = root / "duplicate-rom"
        duplicate_dir.mkdir()
        duplicate_rom = duplicate_dir / rom.name
        duplicate_rom.write_bytes(rom.read_bytes())
        duplicate_game, _ = reopened.import_file("game", duplicate_rom)
        reopened.execute("UPDATE item SET platform='nes' WHERE id=?", (duplicate_game,))
        direct_game_downloads = providers.direct.urls.count(selected["game"].image_url)
        providers.apply(reopened, duplicate_game, selected["game"])
        if not reopened.item(duplicate_game)["artwork"]:
            raise RuntimeError("Cached live game artwork was not reused")
        if providers.direct.urls.count(selected["game"].image_url) != direct_game_downloads:
            raise RuntimeError("The duplicate game item re-downloaded already cached artwork")
        print("Cached artwork reuse: second game item created without another HTTP request")

    print(f"\nLive artwork screenshots: {output.resolve()}")
    print("The temporary media library has been removed; screenshot evidence is retained.")


if __name__ == "__main__":
    main()
