"""Live media-specific artwork matching, Qt preview and persistence acceptance.

Only synthetic source files and a disposable SQLite library are created. The
script downloads artwork images, not ROMs, movies, audio, or episodes. TMDB live
checks run only when a read token is already saved in the OS keyring.
"""
from datetime import datetime, timezone
import json
import hashlib
from pathlib import Path
import sys
import time
from tempfile import TemporaryDirectory
from urllib.error import HTTPError
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener

from PySide6.QtGui import QImageReader, QPixmap
from PySide6.QtWidgets import QApplication

from kiddos_manager.artwork_providers import (
    ArtworkProviders, _ArchiveRedirect, _SameHostRedirect,
)
from kiddos_manager.credentials import CredentialStore
from kiddos_manager.library import Library
from kiddos_manager.ui import ArtworkMatchDialog


def public_url(url):
    parsed = urlsplit(url)
    return f"{parsed.scheme}://{parsed.netloc}{parsed.path}"


class TraceResponse:
    def __init__(self, response, url, events):
        self.response = response
        self.url = url
        self.events = events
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
            record = {
                "type": "response",
                "status": getattr(self.response, "status", None),
                "url": self.url,
                "final_url": public_url(self.response.geturl()),
                "content_type": self.response.headers.get("Content-Type"),
                "content_length": self.response.headers.get("Content-Length"),
                "body_bytes": self.bytes_read,
            }
            self.events.append(record)
            print(f"HTTP body: {self.bytes_read} bytes; final URL={record['final_url']}")


class TracingSameHostRedirect(_SameHostRedirect):
    def __init__(self, events):
        self.events = events

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        print(f"HTTP redirect {code}: {public_url(req.full_url)} -> {public_url(newurl)}")
        self.events.append({"type": "redirect", "status": code,
                            "from": public_url(req.full_url), "to": public_url(newurl)})
        return super().redirect_request(req, fp, code, msg, headers, newurl)


class TracingArchiveRedirect(_ArchiveRedirect):
    def __init__(self, events):
        self.events = events

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        print(f"HTTP archive redirect {code}: {public_url(req.full_url)} -> {public_url(newurl)}")
        self.events.append({"type": "redirect", "status": code,
                            "from": public_url(req.full_url), "to": public_url(newurl)})
        return super().redirect_request(req, fp, code, msg, headers, newurl)


class TracingOpener:
    def __init__(self, opener, events):
        self.opener = opener
        self.events = events
        self.calls = []

    def open(self, request, timeout):
        url = public_url(request.full_url)
        self.calls.append(url)
        request_headers = {}
        for name, value in request.header_items():
            request_headers[name] = "<redacted>" if name.casefold() == "authorization" else value
        self.events.append({"type": "request", "method": "GET", "url": url,
                            "headers": request_headers})
        print(f"HTTP request: GET {url}; headers={request_headers}")
        try:
            response = self.opener.open(request, timeout=timeout)
        except HTTPError as error:
            print(f"HTTP response: {error.code} {error.reason} for {url}")
            self.events.append({"type": "response_error", "status": error.code, "url": url,
                                "reason": str(error.reason)})
            raise
        except Exception as error:
            self.events.append({"type": "request_error", "url": url,
                                "error": type(error).__name__})
            raise
        print(f"HTTP response: {getattr(response, 'status', '?')} {public_url(response.geturl())}; "
              f"Content-Type={response.headers.get('Content-Type')}; "
              f"Content-Length={response.headers.get('Content-Length')}")
        return TraceResponse(response, url, self.events)


def capture_dialog(app, source_title, matches, screenshot):
    dialog = ArtworkMatchDialog(matches, source_title=source_title)
    dialog.resize(840, 570)
    dialog.show()
    app.processEvents()
    pixmap = dialog.preview.pixmap()
    if pixmap is None or pixmap.isNull():
        raise RuntimeError(f"Qt selection dialog did not render the live preview for {source_title}")
    if not dialog.grab().save(str(screenshot), "PNG"):
        raise RuntimeError(f"Could not save {screenshot}")
    first = matches[0]
    print(f"Qt artwork dialog: {source_title} → {first.title}; preview={pixmap.width()}x{pixmap.height()}")
    print(f"Qt screenshot: {screenshot}")
    dialog.use_button.click()
    if dialog.action != {"action": "use", "index": 0}:
        raise RuntimeError("Qt artwork selection button did not choose the displayed live match")
    app.processEvents()
    return dialog.action


def choose_previewable(providers, library, candidates, source_title, screenshot):
    previewable = []
    failures = []
    for match in candidates:
        if providers.preview(library, match):
            previewable.append(match)
        else:
            failures.append(f"{match.provider} {match.title}: {match.preview_error}")
    if not previewable:
        raise RuntimeError(f"No downloadable cover for {source_title}: " + "; ".join(failures))
    action = capture_dialog(QApplication.instance(), source_title, previewable, screenshot)
    return previewable[action["index"]], failures


def persist_and_verify(providers, library, item_id, match):
    if not providers.apply(library, item_id, match):
        raise RuntimeError(f"Could not apply {match.provider} artwork for {match.title}")
    row = library.item(item_id)
    path = library.art / row["artwork"]
    reader = QImageReader(str(path))
    image = reader.read()
    if image.isNull():
        raise RuntimeError(f"Persisted image failed Qt decoding: {reader.errorString()}")
    if not library.artwork_credits(item=item_id):
        raise RuntimeError(f"Provider attribution was not persisted for {match.title}")
    return {"artwork": row["artwork"], "width": image.width(), "height": image.height(),
            "sha256": __import__("hashlib").sha256(path.read_bytes()).hexdigest()}


def add_source(library, root, kind, file_name, *, title=None, artist=None, album=None,
               album_mbid=None, platform=None, season_name=None, season_number=None):
    if kind == "season":
        path = None
        item_id = library.container("season", f"{season_name} Season {season_number:02d}",
                                    [], season_name, season_number)
    else:
        path = root / file_name
        path.write_bytes(b"Synthetic metadata-only acceptance source; no media payload.")
        item_id, _ = library.import_file(kind, path)
        if kind == "game":
            library.execute("UPDATE item SET platform=? WHERE id=?", (platform or "arcade", item_id))
        elif kind == "track":
            library.execute("UPDATE item SET title=?,album=?,artist=?,album_mbid=? WHERE id=?",
                            (title or album, album, artist, album_mbid, item_id))
        elif kind == "movie" and title:
            library.execute("UPDATE item SET title=? WHERE id=?", (title, item_id))
    return item_id, path


def run_case(providers, library, app, output, *, kind, slug, source_title,
             item_id, matches, expected_title):
    if not matches:
        raise RuntimeError(f"No media-specific {kind} result for {source_title}")
    matching = [match for match in matches if expected_title.casefold() in match.title.casefold()]
    if not matching:
        raise RuntimeError(f"Provider results do not identify {expected_title!r} for {source_title}: "
                           + ", ".join(match.title for match in matches))
    screenshot = output / f"{kind}-{slug}.png"
    selected, failures = choose_previewable(providers, library, matching, source_title, screenshot)
    persisted = persist_and_verify(providers, library, item_id, selected)
    result = {
        "kind": kind, "source_title": source_title, "matched_title": selected.title,
        "provider": selected.provider, "subtitle": selected.subtitle,
        "image_url": public_url(selected.image_url), "preview_url": public_url(selected.preview_url or selected.image_url),
        "confident": selected.confident, "screenshot": screenshot.name,
        "preview_failures": failures, "persisted": persisted,
    }
    return result, selected


def main():
    base = Path("build/ux-acceptance/live-artwork-relevance")
    base.mkdir(parents=True, exist_ok=True)
    output = base / datetime.now().strftime("%Y%m%d-%H%M%S")
    output.mkdir()
    app = QApplication.instance() or QApplication([])
    results = []
    persisted_items = []
    first_game_match = None
    first_game_source_title = ""
    first_tmdb_match = None
    first_tmdb_source_title = ""
    first_tmdb_item = None
    movie_cache_reuse = {}
    with TemporaryDirectory(prefix="media-artwork-relevance-", dir="build/ux-acceptance") as temporary:
        root = Path(temporary)
        library = Library(root / "library")
        credentials = CredentialStore()
        providers = ArtworkProviders(
            credential_store=credentials,
            opener=None,
            archive_opener=None)
        direct_events = []
        archive_events = []
        providers.direct = TracingOpener(
            build_opener(TracingSameHostRedirect(direct_events)), direct_events)
        providers.archive = TracingOpener(
            build_opener(TracingArchiveRedirect(archive_events)), archive_events)

        arcade_cases = (
            ("bublbobl", "Bubble Bobble"),
            ("twinbee", "TwinBee"),
            ("tmnt", "Teenage Mutant Ninja Turtles"),
            ("sailormn", "Sailor Moon"),
        )
        for shortname, expected in arcade_cases:
            item, path = add_source(library, root, "game", shortname + ".zip", platform="arcade")
            row = library.item(item)
            matches = providers.search(library, item, "game")
            record, selected = run_case(providers, library, app, output, kind="game", slug=shortname,
                source_title=f"{row['title']} · {path.name}", item_id=item, matches=matches,
                expected_title=expected)
            results.append(record)
            persisted_items.append((record["source_title"], "game", item))
            if shortname == "bublbobl":
                first_game_match = selected
                first_game_source_title = record["source_title"]

        music_cases = (
            ("Abbey Road", "The Beatles", "ed787f95-6668-4767-889c-0e4a720c739f"),
            ("The Dark Side of the Moon", "Pink Floyd", "25fbfbb4-b1ee-4448-aadf-ae3bc2e2dd27"),
            ("Thriller", "Michael Jackson", None),
        )
        for index, (album, artist, mbid) in enumerate(music_cases, start=1):
            item, path = add_source(library, root, "track", f"{artist} - {album}.mp3",
                                    title=album, artist=artist, album=album, album_mbid=mbid)
            effective_mbid = mbid
            identification = "tagged MusicBrainz release ID" if mbid else "live MusicBrainz title/artist search"
            try:
                matches = providers.search(library, item, "track")
            except (OSError, ValueError) as error:
                if mbid:
                    raise
                print(f"MusicBrainz live search unavailable for {album}: {error}")
                # A tagged MusicBrainz release ID is the supported offline
                # fallback. This known ID came from a live MusicBrainz record.
                effective_mbid = "d57c1641-f9e7-4a40-b6d9-e156e3230137"
                identification = "known MusicBrainz release ID after live title search returned an error"
                matches = providers._music_matches(library, album, artist, effective_mbid)
            record, _ = run_case(providers, library, app, output, kind="music", slug=f"album-{index}",
                source_title=f"{artist} — {album} · {path.name}", item_id=item, matches=matches,
                expected_title=album)
            record["artist"] = artist
            record["release_mbid"] = effective_mbid or "resolved by MusicBrainz title/artist search"
            record["identification"] = identification
            results.append(record)
            persisted_items.append((record["source_title"], "track", item))

        tv_cases = (("Friends", 1, "1994"), ("Breaking Bad", 1, "2008"),
                    ("Stranger Things", 4, "2016"))
        for index, (show, season_number, year) in enumerate(tv_cases, start=1):
            item, _path = add_source(library, root, "season", "", season_name=show,
                                     season_number=season_number)
            matches = providers.search(library, item, "season")
            matching = [match for match in matches if match.title.startswith(f"{show} · Season {season_number}")
                        and year in match.subtitle]
            record, _ = run_case(providers, library, app, output, kind="tv", slug=f"season-{index}",
                source_title=f"{show} · Season {season_number}", item_id=item, matches=matching,
                expected_title=show)
            results.append(record)
            persisted_items.append((record["source_title"], "season", item))

        token = ""
        tmdb_state = "not configured"
        try:
            token = credentials.get("tmdb_api_read_token") or ""
        except RuntimeError:
            tmdb_state = "OS keyring unavailable"
        if token:
            movie_cases = (("The Matrix", "1999"), ("Jurassic Park", "1993"),
                           ("The Lord of the Rings: The Fellowship of the Ring", "2001"))
            for index, (movie_title, year) in enumerate(movie_cases, start=1):
                source = f"{movie_title} ({year}).mp4"
                item, path = add_source(library, root, "movie", source, title=f"{movie_title} ({year})")
                matches = providers.search(library, item, "movie")
                record, selected = run_case(providers, library, app, output, kind="movie", slug=f"film-{index}",
                    source_title=f"{movie_title} ({year}) · {path.name}", item_id=item,
                    matches=matches, expected_title=movie_title)
                record["release_year"] = year
                results.append(record)
                persisted_items.append((record["source_title"], "movie", item))
                if index == 1:
                    first_tmdb_match = selected
                    first_tmdb_source_title = record["source_title"]
                    first_tmdb_item = item
            tmdb_state = "live searched, downloaded, Qt-decoded, and persisted"
        else:
            print("TMDB live movie cases not run: no token is configured in the operating-system keyring.")
            print("Add the API Read Access Token in Settings → Artwork provider settings, then rerun this script.")

        # A duplicate device assignment shares the cached source image without
        # a second download.
        if first_game_match is None:
            raise RuntimeError("Bubble Bobble live match was not prepared for cache-reuse verification")
        duplicate_path = root / "bublbobl-second-device.zip"
        duplicate_path.write_bytes(b"Synthetic metadata-only acceptance source; no media payload.")
        duplicate, _ = library.import_file("game", duplicate_path)
        library.execute("UPDATE item SET platform='arcade' WHERE id=?", (duplicate,))
        source_count = providers.direct.calls.count(public_url(first_game_match.image_url))
        if not providers.apply(library, duplicate, first_game_match):
            raise RuntimeError("A second device collection did not reuse cached Bubble Bobble artwork")
        if providers.direct.calls.count(public_url(first_game_match.image_url)) != source_count:
            raise RuntimeError("Cached artwork reuse unexpectedly downloaded Bubble Bobble a second time")
        persisted_items.append((f"Shared reuse of {first_game_source_title}", "game", duplicate))

        if first_tmdb_match is not None:
            duplicate_path = root / "The Matrix (1999) - second device.mp4"
            duplicate, _ = add_source(library, root, "movie", duplicate_path.name,
                                      title="The Matrix (1999)")
            image_url = public_url(first_tmdb_match.image_url)
            requests_before = providers.direct.calls.count(image_url)
            if not providers.apply(library, duplicate, first_tmdb_match):
                raise RuntimeError("A second device collection did not reuse cached TMDB poster artwork")
            requests_after = providers.direct.calls.count(image_url)
            if requests_after != requests_before:
                raise RuntimeError("Cached TMDB poster reuse unexpectedly downloaded the poster again")
            if library.item(duplicate)["artwork"] != library.item(first_tmdb_item)["artwork"]:
                raise RuntimeError("A second device did not receive the persisted TMDB poster asset")
            movie_cache_reuse = {
                "source_title": first_tmdb_source_title,
                "provider": first_tmdb_match.provider,
                "shared_artwork": library.item(duplicate)["artwork"],
                "download_requests_before": requests_before,
                "download_requests_after": requests_after,
                "new_download_performed": False,
            }
            persisted_items.append((f"Shared reuse of {first_tmdb_source_title}", "movie", duplicate))

        reopened = Library(root / "library")
        for source_title, kind, match_item in persisted_items:
            row = reopened.item(match_item)
            if not row["artwork"]:
                raise RuntimeError(f"Artwork was not persisted for {source_title}")
            decoded = QImageReader(str(reopened.art / row["artwork"])).read()
            if decoded.isNull() or not reopened.artwork_credits(item=match_item):
                raise RuntimeError(f"Artwork or attribution was not persisted for {source_title}")

    report = {
        "created_at": datetime.now(timezone.utc).isoformat(),
        "source_media": "Synthetic metadata-only files; no entertainment payloads were used.",
        "tmdb_status": tmdb_state,
        "cases": results,
        "movie_cache_reuse": movie_cache_reuse,
        "http": {"provider_requests": direct_events, "archive_image_requests": archive_events},
        "screenshots": {
            path.name: hashlib.sha256(path.read_bytes()).hexdigest()
            for path in sorted(output.glob("*.png"))
        },
    }
    (output / "evidence.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n",
                                           encoding="utf-8")
    print(f"\nLive artwork results: {len(results)} cases; TMDB: {tmdb_state}")
    print(f"Screenshots and provider evidence: {output.resolve()}")


if __name__ == "__main__":
    main()
