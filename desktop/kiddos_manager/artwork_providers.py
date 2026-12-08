"""Cross-platform, user-triggered metadata and artwork providers.

The module performs bounded HTTPS requests only. Source media is never sent
to a provider; searches contain only titles, years, platform names, and
MusicBrainz identifiers already present in local tags.
"""
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
import json
from pathlib import Path
import re
import shutil
import subprocess
from time import monotonic, sleep
from urllib.error import HTTPError, URLError
from urllib.parse import quote, urlencode, urlparse
from urllib.request import HTTPRedirectHandler, Request, build_opener
from uuid import UUID, uuid4

from PySide6.QtCore import QRect, QSize, Qt
from PySide6.QtGui import QImage, QImageReader, QPainter

from .artwork import store_image
from .library import digest
from .metadata import normalize

USER_AGENT = "KiddOS-Media-Manager/0.2 (https://github.com/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch)"
MAX_JSON = 2 * 1024 * 1024
MAX_ART = 8 * 1024 * 1024
MAX_PREVIEW = 2 * 1024 * 1024
OPENVERSE = "https://api.openverse.org/v1/images/"
MUSICBRAINZ = "https://musicbrainz.org/ws/2/release/"
TVMAZE = "https://api.tvmaze.com"

LIBRETRO_REPOS = {
    "gb": "Nintendo - Game Boy", "gbc": "Nintendo - Game Boy Color",
    "gba": "Nintendo - Game Boy Advance", "nes": "Nintendo - Nintendo Entertainment System",
    "snes": "Nintendo - Super Nintendo Entertainment System",
    "genesis": "Sega - Mega Drive - Genesis", "ngp": "SNK - Neo Geo Pocket",
    "ngpc": "SNK - Neo Geo Pocket Color", "arcade": "FBNeo - Arcade Games",
}
YEAR = re.compile(r"(?<!\d)((?:18|19|20)\d{2})(?!\d)")
INVALID_THUMBNAIL = re.compile(r'[&*/:`<>?\\|]')
ARCADE_SHORTNAME = re.compile(r"^[A-Za-z0-9_.+-]{1,80}$")


@dataclass
class ArtworkMatch:
    title: str
    provider: str
    image_url: str
    page_url: str = ""
    creator: str = ""
    license_name: str = ""
    license_url: str = ""
    attribution: str = ""
    subtitle: str = ""
    preview_url: str = ""
    confident: bool = False
    preview_path: str = ""
    fallback_urls: tuple = ()
    preview_error: str = ""


def media_title_year(value):
    """Return a human-readable query title and a year inferred from a filename."""
    text = str(value or "")
    suffix = Path(text).suffix.casefold()
    if suffix in {".mp4", ".mkv", ".avi", ".mov", ".m4v", ".webm", ".ts", ".mpeg",
                  ".mpg", ".mp3", ".m4a", ".aac", ".flac", ".ogg", ".opus", ".wav",
                  ".wma", ".aiff", ".nes", ".sfc", ".smc", ".gb", ".gbc", ".gba",
                  ".gen", ".md", ".smd", ".ngp", ".ngc", ".zip", ".7z"}:
        text = text[:-len(suffix)]
    text = text.replace("_", " ")
    if " " not in text.strip():
        text = text.replace(".", " ")
    year_matches = list(YEAR.finditer(text))
    year_match = year_matches[-1] if year_matches else None
    year = year_match.group(1) if year_match else ""
    if year_match:
        text = text[:year_match.start()] + " " + text[year_match.end():]
    # Strip common release tags without discarding the rest of a title.
    text = re.sub(r"\[[^\]]{1,80}\]|\((?:USA|US|Europe|Japan|World|1080p|720p|2160p|BluRay|WEB-DL|DVDRip)[^)]*\)",
                  " ", text, flags=re.IGNORECASE)
    text = re.sub(r"\b(?:2160p|1080p|720p|480p|bluray|blu-ray|web[ ._-]?dl|webrip|dvdrip|h\.?264|x264)\b.*$",
                  " ", text, flags=re.IGNORECASE)
    text = re.sub(r"\s+", " ", text).strip(" -_[]()")
    return text[:200], year


def _safe_url(value):
    if not isinstance(value, str):
        return False
    parsed = urlparse(value)
    return (parsed.scheme == "https" and bool(parsed.hostname) and not parsed.username
            and not parsed.password and parsed.port in (None, 443))


def _image_suffix(data):
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        return ".png"
    if data.startswith(b"\xff\xd8\xff"):
        return ".jpg"
    if len(data) >= 12 and data[:4] == b"RIFF" and data[8:12] == b"WEBP":
        return ".webp"
    return ""


def _preview_failure(error):
    message = str(error).casefold()
    if "http 404" in message or "http 410" in message:
        return "This image is no longer available. Try another result or search again."
    if "http 406" in message:
        return "The artwork provider cannot serve this preview. Try another result or choose a local image."
    if "http 403" in message or "http 429" in message or "http 503" in message:
        return "The artwork provider is temporarily unavailable. Try another result or search again."
    if "could not be downloaded" in message or "search is unavailable" in message:
        return "KiddOS could not reach this image. Check the connection or try another result."
    return "KiddOS could not display this image. Try another result or choose a local image."


class _ArchiveRedirect(HTTPRedirectHandler):
    """Follow CAA's redirect only to the Internet Archive, upgrading HTTP."""
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        parsed = urlparse(newurl)
        host = (parsed.hostname or "").lower()
        if (parsed.scheme not in {"http", "https"} or parsed.username is not None
            or parsed.password is not None or parsed.port not in (None, 80, 443)
            or not (host == "archive.org" or host.endswith(".archive.org"))):
            return None
        return super().redirect_request(req, fp, code, msg, headers,
                                        parsed._replace(scheme="https").geturl())


class _SameHostRedirect(HTTPRedirectHandler):
    """Allow HTTPS redirects only when the destination remains on the same host."""
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        source = urlparse(req.full_url)
        target = urlparse(newurl)
        if (target.scheme != "https" or target.username is not None or target.password is not None
            or target.port not in (None, 443)
            or (target.hostname or "").casefold() != (source.hostname or "").casefold()):
            return None
        return super().redirect_request(req, fp, code, msg, headers, newurl)


class ArtworkProviders:
    """Search public providers and cache validated artwork in the local library."""
    def __init__(self, opener=None, archive_opener=None):
        self.direct = opener or build_opener(_SameHostRedirect())
        self.archive = archive_opener or build_opener(_ArchiveRedirect())
        self.musicbrainz_retry_at = 0.0

    @staticmethod
    def _now():
        return datetime.now(timezone.utc)

    def _json(self, library, cache_key, url, ttl, *, musicbrainz=False):
        cached = library.cached_search(cache_key)
        if cached is not None:
            return json.loads(cached)
        if musicbrainz:
            delay = self.musicbrainz_retry_at - monotonic()
            if delay > 0:
                sleep(min(delay, 1.1))
            self.musicbrainz_retry_at = monotonic() + 1.1
        request = Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
        try:
            with self.direct.open(request, timeout=10) as response:
                data = response.read(MAX_JSON + 1)
        except HTTPError as error:
            retry = error.headers.get("Retry-After", "")
            if musicbrainz and error.code in {429, 503}:
                self.musicbrainz_retry_at = monotonic() + (float(retry) if retry.isdecimal() else 5.0)
            raise ValueError(f"Artwork search service returned HTTP {error.code}.") from None
        except (OSError, URLError) as error:
            raise ValueError("Artwork search is unavailable. You can choose artwork from your computer.") from error
        if len(data) > MAX_JSON:
            raise ValueError("Artwork search response exceeded the safe size limit.")
        try:
            result = json.loads(data)
        except (UnicodeDecodeError, json.JSONDecodeError):
            raise ValueError("Artwork search returned invalid data.") from None
        library.cache_search(cache_key, json.dumps(result, ensure_ascii=False),
                             (self._now() + timedelta(seconds=ttl)).isoformat())
        return result

    def search(self, library, item_id, kind, query=None, *, year=None, skip_direct=False,
               allow_existing=False):
        row = library.item(item_id)
        if row["artwork"] and not allow_existing:
            return []
        if kind == "game":
            title, inferred_year = media_title_year(query or Path(row["source"]).stem)
            title = self._arcade_title(row, title)
            if not skip_direct:
                direct = self._libretro_match(row, title)
                if direct:
                    return [direct]
            return self._openverse_matches(library, title, "video game box art", kind="game")
        if kind == "movie":
            title, inferred_year = media_title_year(query or row["title"])
            year = year or inferred_year
            query_text = f"{title} {year} movie poster".strip()
            return self._openverse_matches(library, query_text, "movie poster", kind="movie",
                                           exact_title=title)
        if kind == "season":
            return self._tvmaze_matches(library, item_id, query)
        if kind == "track":
            return self._music_matches(library, row["album"], row["artist"], row["album_mbid"])
        if kind == "playlist":
            tracks = library.members(item_id)
            albums = {(normalize(track["album"] or ""), normalize(track["artist"] or ""))
                      for track in tracks if track["album"] and track["artist"]}
            if len(albums) == 1 and tracks:
                album = next(track["album"] for track in tracks if track["album"])
                artist = next((track["artist"] for track in tracks if track["artist"]), "")
                identifiers = {track["album_mbid"] for track in tracks if track["album_mbid"]}
                mbid = next(iter(identifiers)) if len(identifiers) == 1 else None
                return self._music_matches(library, album, artist, mbid)
        return []

    def _openverse_matches(self, library, query, category, *, kind, exact_title=""):
        parameters = urlencode({"q": query, "page_size": 6, "mature": "false"})
        result = self._json(library, f"openverse:{category}:{normalize(query)}", OPENVERSE + "?" + parameters,
                            24 * 3600)
        matches = []
        for item in result.get("results", []) if isinstance(result, dict) else []:
            if not isinstance(item, dict):
                continue
            image = item.get("thumbnail")
            title = item.get("title")
            if (not _safe_url(image) or urlparse(image).hostname != "api.openverse.org"
                or not isinstance(title, str) or not title.strip()):
                continue
            license_code = str(item.get("license") or "").upper()
            license_version = str(item.get("license_version") or "")
            license_name = (f"{license_code} {license_version}").strip()
            creator = str(item.get("creator") or "Unknown creator")[:200]
            page = item.get("foreign_landing_url") or item.get("detail_url") or ""
            license_url = item.get("license_url") or ""
            attribution = item.get("attribution") or ""
            title_exact = normalize(title) == normalize(exact_title) if exact_title else False
            useful_tags = {normalize(tag.get("name", "")) for tag in item.get("tags", [])
                           if isinstance(tag, dict)}
            # Openverse does not provide reliable release-year metadata. Keep
            # candidate art in a choice dialog even for a title-only match.
            confident = False
            subtitle = " · ".join(part for part in (creator, license_name or "license not stated") if part)
            matches.append(ArtworkMatch(title.strip(), "Openverse", image, str(page), creator,
                                        license_name, str(license_url), str(attribution), subtitle,
                                        image, confident))
        matches.sort(key=lambda match: (
            normalize(match.title) != normalize(exact_title) if exact_title else False,
            not ("poster" in normalize(match.title) or "poster" in match.subtitle.casefold()),
            match.license_name.casefold() not in {"cc0 1.0", "pdm"},
            match.title.casefold()))
        return matches[:6]

    def _tvmaze_matches(self, library, item_id, query=None):
        row = library.item(item_id)
        title, requested_year = media_title_year(query or row["group_name"] or row["title"])
        number = row["number"]
        params = urlencode({"q": title})
        results = self._json(library, f"tvmaze:search:{normalize(title)}", f"{TVMAZE}/search/shows?{params}",
                             3600)
        matches = []
        for hit in results if isinstance(results, list) else []:
            show = hit.get("show") if isinstance(hit, dict) else None
            if not isinstance(show, dict) or not isinstance(show.get("id"), int):
                continue
            show_name = str(show.get("name") or "").strip()
            if not show_name:
                continue
            exact = normalize(show_name) == normalize(title)
            season_image = ""
            try:
                seasons = self._json(library, f"tvmaze:seasons:{show['id']}",
                                     f"{TVMAZE}/shows/{show['id']}/seasons", 3600)
                season = next((entry for entry in seasons if isinstance(entry, dict)
                               and entry.get("number") == number), None)
                season_image = ((season or {}).get("image") or {}).get("original") or ""
            except (OSError, ValueError, TypeError):
                pass
            image = season_image or (show.get("image") or {}).get("original") or ""
            if not _safe_url(image):
                continue
            premiered = str(show.get("premiered") or "")[:4]
            if requested_year and premiered and requested_year != premiered:
                continue
            url = str(show.get("url") or "")
            matches.append(ArtworkMatch(
                f"{show_name} · Season {number}", "TVmaze", image, url, "TVmaze",
                "CC BY-SA (metadata)", "https://creativecommons.org/licenses/by-sa/",
                "TVmaze show and season data", f"{show_name} · {premiered or 'year unknown'}"
                + (" · season artwork" if season_image else " · show artwork"),
                season_image or (show.get("image") or {}).get("medium") or image,
                confident=exact and bool(premiered) and len([m for m in results
                    if isinstance(m, dict) and isinstance(m.get("show"), dict)
                    and normalize(m["show"].get("name", "")) == normalize(title)
                    and (not requested_year or str(m["show"].get("premiered") or "")[:4] == requested_year)]) == 1))
        return matches[:6]

    def _music_matches(self, library, album, artist, mbid):
        if mbid:
            try:
                valid = str(UUID(mbid))
            except (ValueError, TypeError, AttributeError):
                valid = ""
            if valid:
                return [ArtworkMatch(str(album or "Album cover"), "Cover Art Archive",
                                     f"https://coverartarchive.org/release/{valid}/front-500",
                                     f"https://musicbrainz.org/release/{valid}",
                                     "MusicBrainz contributors", "Rights remain with artwork owners",
                                     "https://musicbrainz.org/doc/Cover_Art_Archive",
                                     "Cover Art Archive release cover",
                                     "Embedded release identifier; exact album release", confident=True)]
        if not album or not artist:
            return []
        query = f'release:"{album}" AND artist:"{artist}"'
        url = MUSICBRAINZ + "?" + urlencode({"query": query, "fmt": "json", "limit": 5})
        result = self._json(library, f"musicbrainz:{normalize(album)}:{normalize(artist)}", url,
                            30 * 24 * 3600, musicbrainz=True)
        releases = result.get("releases", []) if isinstance(result, dict) else []
        matches = []
        exact = []
        for entry in releases:
            if not isinstance(entry, dict) or not isinstance(entry.get("id"), str):
                continue
            title = str(entry.get("title") or "")
            credits = " ".join(str(credit.get("name") or "") for credit in entry.get("artist-credit", [])
                               if isinstance(credit, dict))
            if normalize(title) == normalize(album) and normalize(artist) in normalize(credits):
                exact.append(entry)
        # Only a unique title+artist release is safe to auto-apply; remasters
        # and edition choices are shown to the parent.
        for entry in exact:
            release_id = entry["id"]
            matches.append(ArtworkMatch(
                str(entry.get("title") or album), "Cover Art Archive",
                f"https://coverartarchive.org/release/{release_id}/front-500",
                f"https://musicbrainz.org/release/{release_id}",
                "MusicBrainz contributors", "Rights remain with artwork owners",
                "https://musicbrainz.org/doc/Cover_Art_Archive", "Cover Art Archive release cover",
                f"{credits} · {entry.get('date') or 'date unknown'}",
                confident=len(exact) == 1))
        return matches[:6]

    def _libretro_match(self, row, title):
        platform = row["platform"]
        system = LIBRETRO_REPOS.get(platform)
        if not system:
            return None
        source_stem = Path(row["source"]).stem
        # Libretro's public thumbnail database is keyed by exact playlist names.
        # The imported basename is the strongest key; the cleaned title is a
        # second conventional form for arcade sets and hand-renamed cartridges.
        clean = INVALID_THUMBNAIL.sub("_", title).strip()
        source_name = source_stem + ".png"
        title_name = clean + ".png" if clean else ""
        names = ([title_name, source_name] if platform == "arcade"
                 else [source_name, title_name])
        names = list(dict.fromkeys(name for name in names if name))
        repo = system.replace(" ", "_")
        urls = tuple("https://raw.githubusercontent.com/libretro-thumbnails/" + quote(repo, safe="_")
                     + "/master/Named_Boxarts/" + quote(INVALID_THUMBNAIL.sub("_", name), safe="")
                     for name in names)
        if not urls:
            return None
        return ArtworkMatch(title, "Libretro thumbnails", urls[0],
                            "https://github.com/libretro-thumbnails/libretro-thumbnails",
                            "Libretro thumbnail contributors", "Per-image rights vary",
                            "https://github.com/libretro-thumbnails/libretro-thumbnails",
                            "Libretro thumbnail repository; original artwork rights remain with their owners",
                            f"{system} · exact ROM filename", urls[0], confident=True,
                            fallback_urls=urls[1:])

    @staticmethod
    def _arcade_title(row, title):
        if row["platform"] != "arcade":
            return title
        shortname = Path(row["source"]).stem
        if not ARCADE_SHORTNAME.fullmatch(shortname):
            return title
        executable = shutil.which("mame") or shutil.which("mame.exe")
        if not executable:
            return title
        try:
            result = subprocess.run([executable, "-listfull", shortname], capture_output=True,
                                    text=True, timeout=4, check=False)
        except (OSError, subprocess.TimeoutExpired):
            return title
        if result.returncode:
            return title
        for line in result.stdout.splitlines():
            match = re.match(r"^\s*" + re.escape(shortname) + r"\s+\"?(.+?)\"?\s*$", line)
            if match and match.group(1).strip().casefold() != shortname.casefold():
                return match.group(1).strip()[:200]
        return title

    def _download(self, url, *, limit=MAX_ART, archive=False):
        if not _safe_url(url):
            raise ValueError("Artwork provider returned an unsafe image URL.")
        host = (urlparse(url).hostname or "").lower()
        allowed = (host == "coverartarchive.org" or host.endswith(".coverartarchive.org")
                   or host == "api.openverse.org" or host == "raw.githubusercontent.com"
                   or host == "static.tvmaze.com")
        if not allowed:
            raise ValueError("Artwork image host is not one of the selected providers.")
        opener = self.archive if archive else self.direct
        # Openverse's image endpoint rejects image/* with HTTP 406 even when
        # the resource is a valid JPEG. A wildcard lets the provider choose
        # its image format; the byte signature below still rejects non-images.
        request = Request(url, headers={"User-Agent": USER_AGENT, "Accept": "*/*"})
        try:
            with opener.open(request, timeout=15) as response:
                mime = (response.headers.get("Content-Type") or "").split(";", 1)[0].lower()
                data = response.read(limit + 1)
        except HTTPError as error:
            raise ValueError(f"Artwork image is unavailable (HTTP {error.code}).") from None
        except (OSError, URLError):
            raise ValueError("Artwork image could not be downloaded. You can try another match.") from None
        if len(data) > limit:
            raise ValueError("Artwork image exceeded the download size limit.")
        if not data or (mime and not mime.startswith("image/") and mime != "application/octet-stream"):
            raise ValueError("Artwork provider did not return an image.")
        if not _image_suffix(data):
            raise ValueError("Artwork provider returned an unsupported image format.")
        return data

    @staticmethod
    def _validate_image(path):
        reader = QImageReader(str(path))
        reader.setDecideFormatFromContent(True)
        size = reader.size()
        return size.isValid() and 0 < size.width() * size.height() <= 40_000_000 and reader.canRead()

    def preview(self, library, match):
        if match.preview_path and Path(match.preview_path).is_file():
            match.preview_error = ""
            return match.preview_path
        urls = list(dict.fromkeys(url for url in (match.preview_url, match.image_url) if url))
        last_error = None
        for url in urls:
            raw_path = None
            try:
                data = self._download(url, limit=MAX_PREVIEW,
                                      archive=match.provider == "Cover Art Archive")
                suffix = _image_suffix(data)
                raw_path = library.temp / f"art-preview-source-{uuid4().hex}{suffix}"
                raw_path.write_bytes(data)
                reader = QImageReader(str(raw_path))
                reader.setDecideFormatFromContent(True)
                reader.setAutoTransform(True)
                size = reader.size()
                if (not size.isValid() or size.width() * size.height() > 40_000_000
                    or not reader.canRead()):
                    raise ValueError("KiddOS could not decode this provider image.")
                size.scale(QSize(1024, 1024), Qt.AspectRatioMode.KeepAspectRatio)
                reader.setScaledSize(size)
                image = reader.read()
                if image.isNull():
                    raise ValueError("KiddOS could not decode this provider image.")
                preview = library.temp / f"art-preview-{uuid4().hex}.png"
                if not image.save(str(preview), "PNG"):
                    raise ValueError("KiddOS could not prepare this image preview.")
                match.preview_path = str(preview)
                match.preview_error = ""
                return match.preview_path
            except (OSError, ValueError) as error:
                last_error = error
            finally:
                if raw_path is not None:
                    raw_path.unlink(missing_ok=True)
        match.preview_error = (_preview_failure(last_error) if last_error else
                               "No artwork image was available to preview.")
        return ""

    def apply(self, library, item_id, match, *, replace=False):
        if library.item(item_id)["artwork"] and not replace:
            return False
        last_error = None
        for url in (match.image_url, *match.fallback_urls):
            cached = library.cached_artwork(url)
            if cached and (library.art / cached["artwork"]).is_file():
                if replace:
                    library.execute("DELETE FROM item_artwork_source WHERE item=?", (item_id,))
                library.execute("UPDATE item SET artwork=?,artwork_name=? WHERE id=?",
                                (cached["artwork"], match.provider, item_id))
                library.execute("INSERT OR IGNORE INTO item_artwork_source(item,source_url) VALUES (?,?)",
                                (item_id, url))
                match.image_url = url
                return True
            try:
                data = self._download(url, archive=match.provider == "Cover Art Archive")
            except ValueError as error:
                last_error = error
                continue
            suffix = _image_suffix(data)
            temporary = library.temp / f"art-acquire-{uuid4().hex}{suffix}"
            try:
                temporary.write_bytes(data)
                if not self._validate_image(temporary):
                    last_error = ValueError("The selected result is not a supported image.")
                    continue
                store_image(library, item_id, temporary, match.provider)
                artwork = library.item(item_id)["artwork"]
                match.image_url = url
                library.record_artwork(url, artwork, match.provider,
                                       page_url=match.page_url, creator=match.creator,
                                       license_name=match.license_name,
                                       license_url=match.license_url, attribution=match.attribution,
                                       item=item_id)
                return True
            finally:
                temporary.unlink(missing_ok=True)
        if last_error:
            raise last_error
        raise ValueError("Artwork image is unavailable. Choose another result or a local image.")

    @staticmethod
    def build_playlist_collage(library, playlist_id, tracks):
        covers = []
        for track in tracks:
            if track["artwork"] and track["artwork"] not in covers:
                path = library.art / track["artwork"]
                image = QImage(str(path))
                if not image.isNull():
                    covers.append((track["id"], track["artwork"], image))
            if len(covers) == 4:
                break
        if not covers:
            return False
        if len(covers) == 1:
            library.execute("UPDATE item SET artwork=?,artwork_name=? WHERE id=?",
                            (covers[0][1], "Album artwork from playlist tracks", playlist_id))
            library.copy_artwork_credit(covers[0][0], playlist_id)
            return True
        canvas = QImage(512, 512, QImage.Format.Format_RGB32)
        canvas.fill(0x001B344B)
        painter = QPainter(canvas)
        painter.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        cell = 256
        for index, (_, _, image) in enumerate(covers):
            target = QSize(cell, cell)
            scaled = image.scaled(target, Qt.AspectRatioMode.KeepAspectRatioByExpanding,
                                  Qt.TransformationMode.SmoothTransformation)
            x, y = (index % 2) * cell, (index // 2) * cell
            crop_x = max(0, (scaled.width() - cell) // 2)
            crop_y = max(0, (scaled.height() - cell) // 2)
            painter.drawImage(QRect(x, y, cell, cell), scaled,
                              QRect(crop_x, crop_y, cell, cell))
        painter.end()
        for track_id, _, _ in covers:
            library.copy_artwork_credit(track_id, playlist_id)
        path = library.temp / f"playlist-collage-{uuid4().hex}.png"
        try:
            if not canvas.save(str(path), "PNG"):
                raise OSError("Could not create playlist artwork")
            store_image(library, playlist_id, path, "Playlist artwork collage")
            for track_id, _, _ in covers:
                library.copy_artwork_credit(track_id, playlist_id)
            return True
        finally:
            path.unlink(missing_ok=True)
