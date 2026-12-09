"""Cross-platform, user-triggered metadata and artwork providers.

The module performs bounded HTTPS requests only. Source media is never sent
to a provider; searches contain only titles, years, platform names, and
MusicBrainz identifiers already present in local tags.
"""
from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone
from difflib import SequenceMatcher
import gzip
from io import BytesIO
import json
import hashlib
import os
from pathlib import Path
from pathlib import PurePosixPath
import re
from threading import Lock
from time import monotonic, sleep
import unicodedata
from urllib.error import HTTPError, URLError
from urllib.parse import quote, unquote, urlencode, urlparse
from urllib.request import HTTPRedirectHandler, Request, build_opener
from uuid import UUID, uuid4
from xml.etree import ElementTree

from PySide6.QtCore import QRect, QSize, Qt
from PySide6.QtGui import QImage, QImageReader, QPainter

from .artwork import store_image
from .credentials import CredentialStore
from .library import digest
from .metadata import normalize

USER_AGENT = "KiddOS-Media-Manager/0.2 (https://github.com/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch)"
MAX_JSON = 2 * 1024 * 1024
MAX_LIBRETRO_INDEX = 32 * 1024 * 1024
MAX_GAMELIST_XML = 16 * 1024 * 1024
MAX_ART = 8 * 1024 * 1024
MAX_PREVIEW = 2 * 1024 * 1024
MUSICBRAINZ = "https://musicbrainz.org/ws/2/release/"
TVMAZE = "https://api.tvmaze.com"
TMDB = "https://api.themoviedb.org/3"
SCREENSCRAPER = "https://api.screenscraper.fr/api2/jeuRecherche.php"
SCREENSCRAPER_API_ROOT = "https://api.screenscraper.fr/api2/"
SCREENSCRAPER_SOFTNAME = "KiddOS Media Manager"
ARCADEDB = "https://adb.arcadeitalia.net/service_scraper.php"

LIBRETRO_INDEX_TTL = timedelta(days=30)
LIBRETRO_INDEX_STALE_LIMIT = timedelta(days=365)

SCREENSCRAPER_SYSTEMS = {
    "arcade": 75, "nes": 3, "gb": 9, "gbc": 10, "gba": 12,
    "snes": 4, "genesis": 1, "ngp": 25, "ngpc": 82,
}

LIBRETRO_REPOS = {
    "gb": "Nintendo - Game Boy", "gbc": "Nintendo - Game Boy Color",
    "gba": "Nintendo - Game Boy Advance", "nes": "Nintendo - Nintendo Entertainment System",
    "snes": "Nintendo - Super Nintendo Entertainment System",
    "genesis": "Sega - Mega Drive - Genesis", "ngp": "SNK - Neo Geo Pocket",
    "ngpc": "SNK - Neo Geo Pocket Color", "arcade": "FBNeo - Arcade Games",
}
LIBRETRO_GAME_SYSTEMS = frozenset(LIBRETRO_REPOS)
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
    preview_source_url: str = ""
    preview_data: bytes = field(default=b"", repr=False, compare=False)
    local_image_data: bytes = field(default=b"", repr=False, compare=False)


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


def game_search_title(value):
    """Remove common ROM dump tags while retaining a human-readable title."""
    text = str(value or "")
    if Path(text).suffix.casefold() in {".nes", ".sfc", ".smc", ".gb", ".gbc", ".gba",
                                       ".gen", ".md", ".smd", ".ngp", ".ngc", ".zip", ".7z"}:
        text = Path(text).stem
    text = text.replace("_", " ")
    if " " not in text.strip():
        text = text.replace(".", " ")
    dump_tag = (r"usa|us|europe|japan|world|canada|australia|asia|korea|brazil|"
                r"en(?:\s*,\s*[a-z]{2})*|rev(?:ision)?\s*[a-z0-9.-]*|"
                r"v(?:er(?:sion)?)?\s*[0-9][a-z0-9.-]*|proto(?:type)?|beta|demo|"
                r"sgb\s+enhanced|gb\s+compatible|virtual\s+console|kiosk|"
                r"\d{3,4}in1")
    text = re.sub(rf"\s*\((?:{dump_tag})[^)]*\)\s*", " ", text, flags=re.IGNORECASE)
    text = re.sub(rf"\s*\[(?:{dump_tag})[^\]]*\]\s*", " ", text, flags=re.IGNORECASE)
    text = re.sub(r"\s*[-_]\s*[A-Z0-9]{1,8}$", " ", text)
    text = re.sub(r"\s+", " ", text).strip(" .-_[]()")
    return text[:200]


def normalize_game_basic(title):
    """Filename normalization verified against Libretro's indexed box art."""
    title = re.sub(r"\([^)]*\)", "", str(title or ""))
    return re.sub(r"[^a-z0-9]", "", title.lower())


def normalize_game_improved(title):
    """A second, broader key; callers must still surface normalization collisions."""
    text = unicodedata.normalize("NFKD", str(title or "")).lower()
    text = re.sub(r"\([^)]*\)|\[[^]]*\]", "", text)
    text = text.replace("&", " and ")
    text = re.sub(r"\bdisney['’]s\b", "", text)
    text = re.sub(r"\b(the|a|an)\b", "", text)
    return re.sub(r"[^a-z0-9]", "", text)


def _canonical_game_title(value):
    return normalize(game_search_title(value))


def _game_regions(value):
    text = str(value or "").casefold()
    found = set()
    for tag in re.findall(r"[\[(]([^\])]+)[\])]", text):
        if re.search(r"\b(?:usa|us|u\.s\.|north america|united states)\b", tag):
            found.add("usa")
        if re.search(r"\b(?:europe|eu)\b", tag):
            found.add("europe")
        if re.search(r"\b(?:world|ww|all regions)\b", tag):
            found.add("world")
        if re.search(r"\b(?:japan|jp)\b", tag):
            found.add("japan")
    return frozenset(found)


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


@dataclass(frozen=True)
class ProviderConnectionStatus:
    success: bool
    message: str


def _screenscraper_json(opener, endpoint, credentials):
    """Make one bounded ScreenScraper check without exposing its auth query."""
    params = {
        "devid": credentials["screenscraper_devid"],
        "devpassword": credentials["screenscraper_devpassword"],
        "softname": SCREENSCRAPER_SOFTNAME,
        "output": "json",
    }
    if endpoint == "ssuserInfos.php":
        params.update(ssid=credentials["screenscraper_user"],
                      sspassword=credentials["screenscraper_password"])
    request = Request(SCREENSCRAPER_API_ROOT + endpoint + "?" + urlencode(params),
                      headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
    try:
        with opener.open(request, timeout=10) as response:
            data = response.read(MAX_JSON + 1)
    except HTTPError as error:
        status = error.code
        error.close()
        if status in {401, 403}:
            return None, "rejected"
        if status == 429:
            return None, "busy"
        if status >= 500:
            return None, "unavailable"
        return None, "rejected"
    except (OSError, URLError):
        return None, "unavailable"
    if len(data) > MAX_JSON:
        return None, "unavailable"
    try:
        result = json.loads(data)
    except (UnicodeDecodeError, json.JSONDecodeError):
        return None, "unavailable"
    if not isinstance(result, dict):
        return None, "rejected"
    header = result.get("header")
    if isinstance(header, dict):
        success = header.get("success")
        if success is not None and str(success).casefold() not in {"true", "1", "yes", "ok"}:
            return None, "rejected"
        if header.get("error"):
            return None, "rejected"
    response = result.get("response")
    if not isinstance(response, dict) or not response:
        return None, "rejected"
    return result, "ok"


def test_screenscraper_connection(credentials, opener=None):
    """Verify explicitly entered ScreenScraper credentials using official API checks.

    The caller supplies the values; this function never reads the OS keyring.
    Error results intentionally omit HTTP URLs, response text, and exception
    details because ScreenScraper authentication values are query parameters.
    """
    values = {key: str(credentials.get(key) or "") for key in (
        "screenscraper_devid", "screenscraper_devpassword",
        "screenscraper_user", "screenscraper_password")}
    if not values["screenscraper_devid"].strip() or not values["screenscraper_devpassword"]:
        return ProviderConnectionStatus(False,
            "Enter the ScreenScraper application developer ID and password to test the connection.")
    has_user = bool(values["screenscraper_user"].strip())
    has_password = bool(values["screenscraper_password"])
    if has_user != has_password:
        return ProviderConnectionStatus(False,
            "Enter both personal account fields, or leave both blank to test the application credentials only.")

    direct = opener or build_opener(_SameHostRedirect())
    _, state = _screenscraper_json(direct, "ssinfraInfos.php", values)
    if state == "busy":
        return ProviderConnectionStatus(False,
            "ScreenScraper is rate-limiting requests. Wait briefly and try again.")
    if state == "unavailable":
        return ProviderConnectionStatus(False,
            "Could not reach ScreenScraper. Check your internet connection and try again.")
    if state != "ok":
        return ProviderConnectionStatus(False,
            "ScreenScraper did not accept the application credentials. Check the developer ID and password.")

    if has_user:
        result, state = _screenscraper_json(direct, "ssuserInfos.php", values)
        response = result.get("response", {}) if result else {}
        account = response.get("ssuser") if isinstance(response, dict) else None
        if state == "busy":
            return ProviderConnectionStatus(False,
                "Application credentials are valid, but ScreenScraper is rate-limiting the personal account check.")
        if state == "unavailable":
            return ProviderConnectionStatus(False,
                "Application credentials are valid, but the personal account check could not reach ScreenScraper.")
        if state != "ok" or not isinstance(account, dict) or not account:
            return ProviderConnectionStatus(False,
                "Application credentials are valid, but ScreenScraper did not verify the personal account login. Check its username and password.")
        return ProviderConnectionStatus(True,
            "ScreenScraper verified the application and personal account credentials.")
    return ProviderConnectionStatus(True,
        "ScreenScraper verified the application credentials. The optional personal account was not tested.")


class ArtworkProviders:
    """Search public providers and cache validated artwork in the local library."""
    def __init__(self, opener=None, archive_opener=None, credential_store=None):
        self.direct = opener or build_opener(_SameHostRedirect())
        self.archive = archive_opener or build_opener(_ArchiveRedirect())
        self.credentials = credential_store or CredentialStore()
        self.musicbrainz_retry_at = 0.0
        self.arcadedb_lock = Lock()
        self.libretro_indexes = {}
        self.libretro_retry_after = {}

    @staticmethod
    def _now():
        return datetime.now(timezone.utc)

    def expire_tmdb_cache(self, library):
        """Expire TMDB metadata and image files before their six-month limit."""
        now = self._now()
        cutoff = now - timedelta(days=150)
        expired = library.rows("SELECT source_url,artwork,cached_at FROM acquired_art WHERE provider='TMDB'")
        for record in expired:
            try:
                cached_at = datetime.fromisoformat(record["cached_at"])
                if cached_at.tzinfo is None:
                    cached_at = cached_at.replace(tzinfo=timezone.utc)
            except (TypeError, ValueError):
                cached_at = datetime.min.replace(tzinfo=timezone.utc)
            if cached_at >= cutoff:
                continue
            owners = library.rows("SELECT item FROM item_artwork_source WHERE source_url=?",
                                  (record["source_url"],))
            library.execute("DELETE FROM item_artwork_source WHERE source_url=?",
                            (record["source_url"],))
            for owner in owners:
                rows = library.rows("SELECT artwork,artwork_name FROM item WHERE id=?", (owner["item"],))
                if rows and rows[0]["artwork"] == record["artwork"] and rows[0]["artwork_name"] == "TMDB":
                    library.execute("UPDATE item SET artwork=NULL,artwork_name=NULL WHERE id=?",
                                    (owner["item"],))
            library.execute("DELETE FROM acquired_art WHERE source_url=?", (record["source_url"],))
            still_used = library.rows("SELECT 1 FROM item WHERE artwork=? LIMIT 1", (record["artwork"],))
            artwork_name = str(record["artwork"] or "")
            if not still_used and artwork_name and Path(artwork_name).name == artwork_name:
                (library.art / artwork_name).unlink(missing_ok=True)
        library.execute("DELETE FROM artwork_cache WHERE cache_key LIKE 'tmdb:%' AND expires_at<=?",
                        (now.isoformat(),))

    def _json(self, library, cache_key, url, ttl, *, musicbrainz=False, headers=None):
        cached = library.cached_search(cache_key)
        if cached is not None:
            return json.loads(cached)
        if musicbrainz:
            delay = self.musicbrainz_retry_at - monotonic()
            if delay > 0:
                sleep(min(delay, 1.1))
            self.musicbrainz_retry_at = monotonic() + 1.1
        request_headers = {"User-Agent": USER_AGENT, "Accept": "application/json"}
        if headers:
            request_headers.update(headers)
        request = Request(url, headers=request_headers)
        try:
            with self.direct.open(request, timeout=10) as response:
                data = response.read(MAX_JSON + 1)
                encoding = (response.headers.get("Content-Encoding") or "").casefold()
        except HTTPError as error:
            retry = error.headers.get("Retry-After", "")
            status = error.code
            error.close()
            if musicbrainz and status in {429, 503}:
                self.musicbrainz_retry_at = monotonic() + (float(retry) if retry.isdecimal() else 5.0)
            if status in {401, 403}:
                raise ValueError("The artwork provider rejected its saved credentials or access. Check Settings → Artwork provider settings.") from None
            if status == 429:
                raise ValueError("The artwork provider is busy or rate-limited. Wait briefly, then search again.") from None
            if status in {500, 502, 503, 504}:
                raise ValueError("The artwork provider is temporarily unavailable. Try again later.") from None
            raise ValueError(f"Artwork search service returned HTTP {status}.") from None
        except (OSError, URLError):
            # ScreenScraper's documented API uses authentication query fields;
            # do not retain a URL-bearing network exception as the cause.
            raise ValueError("Artwork search is unavailable. You can choose artwork from your computer.") from None
        if len(data) > MAX_JSON:
            raise ValueError("Artwork search response exceeded the safe size limit.")
        if encoding == "gzip":
            try:
                with gzip.GzipFile(fileobj=BytesIO(data)) as stream:
                    data = stream.read(MAX_JSON + 1)
            except (OSError, EOFError):
                raise ValueError("Artwork search returned invalid compressed data.") from None
            if len(data) > MAX_JSON:
                raise ValueError("Artwork search response exceeded the safe size limit.")
        try:
            result = json.loads(data)
        except (UnicodeDecodeError, json.JSONDecodeError):
            raise ValueError("Artwork search returned invalid data.") from None
        library.cache_search(cache_key, json.dumps(result, ensure_ascii=False),
                             (self._now() + timedelta(seconds=ttl)).isoformat())
        return result

    def _arcadedb_matches(self, library, shortname):
        """Resolve one MAME-style arcade set using ArcadeDB's documented service."""
        shortname = str(shortname or "").strip()
        if not ARCADE_SHORTNAME.fullmatch(shortname):
            return []
        key = shortname.casefold()
        url = f"{ARCADEDB}?{urlencode({'ajax': 'query_mame', 'game_name': key})}"
        cache_key = f"arcadedb:mame:{key}"
        # ArcadeDB recommends a single connection per IP. App imports are
        # already sequential; the lock also protects direct provider clients.
        with self.arcadedb_lock:
            result = self._json(library, cache_key, url, 24 * 3600,
                                headers={"Accept-Encoding": "gzip"})
        records = result.get("result", []) if isinstance(result, dict) else []
        if not isinstance(records, list):
            return []
        matches = []
        for record in records[:4]:
            if not isinstance(record, dict):
                continue
            if str(record.get("game_name") or "").casefold() != key:
                continue
            title = str(record.get("title") or "").strip()
            if not title:
                continue
            flyer = str(record.get("url_image_flyer") or "")
            title_screen = str(record.get("url_image_title") or "")
            images = tuple(image for image in (flyer, title_screen)
                           if _safe_url(image) and
                           (urlparse(image).hostname or "").casefold() == "adb.arcadeitalia.net")
            if not images:
                continue
            year = str(record.get("year") or "").strip()
            maker = str(record.get("manufacturer") or "").strip()
            art_kind = "promotional flyer" if flyer in images else "game title screen"
            parts = [part for part in (year, maker, art_kind) if part]
            page = str(record.get("url") or "")
            if (not _safe_url(page) or
                (urlparse(page).hostname or "").casefold() != "adb.arcadeitalia.net"):
                page = f"https://adb.arcadeitalia.net/?mame={quote(key)}"
            matches.append(ArtworkMatch(
                title, "ArcadeDB", images[0], page, "Arcade Database by motoschifo",
                "Artwork rights remain with their respective owners",
                "https://adb.arcadeitalia.net/service_scraper.php",
                "ArcadeDB data · cite Arcade Database and its contributors",
                " · ".join(parts), images[0], confident=True,
                fallback_urls=images[1:]))
        return matches

    @staticmethod
    def _collection_reference_path(root, raw_path):
        """Normalize an XML path lexically without probing a network share."""
        raw_path = str(raw_path or "").strip()
        if not raw_path:
            return None
        is_file_url = raw_path.casefold().startswith("file:")
        windows_drive = bool(re.match(r"^[A-Za-z]:[\\/]", raw_path))
        parsed = urlparse(raw_path) if is_file_url or "://" in raw_path else None
        if is_file_url and parsed is not None and parsed.scheme.casefold() == "file":
            raw_path = unquote(parsed.path)
            if parsed.netloc:
                raw_path = f"//{parsed.netloc}{raw_path}"
            if os.name == "nt" and re.match(r"^/[A-Za-z]:/", raw_path):
                raw_path = raw_path[1:]
        elif parsed is not None:
            return None
        if os.name != "nt":
            raw_path = raw_path.replace("\\", "/")
        candidate = Path(raw_path).expanduser()
        if windows_drive and os.name != "nt":
            # Keep Windows drive paths inert on other hosts. Relative Windows
            # paths (for example .\\images\\cover.png) are normalized above.
            return None
        if candidate.is_absolute():
            candidate = Path(os.path.abspath(candidate))
            root_absolute = Path(os.path.abspath(root))
            try:
                return candidate.relative_to(root_absolute)
            except ValueError:
                return None
        if ".." in candidate.parts:
            return None
        normalized = Path(os.path.normpath(candidate))
        if normalized == Path("."):
            return None
        return normalized

    @classmethod
    def _resolve_collection_path(cls, root, raw_path, *, strict=False):
        """Resolve one selected gamelist path and reject collection escapes."""
        relative = cls._collection_reference_path(root, raw_path)
        if relative is None:
            return None
        candidate = root / relative
        try:
            candidate = candidate.resolve(strict=strict)
            candidate.relative_to(root)
        except (OSError, RuntimeError, ValueError):
            return None
        return candidate

    def _gamelist_matches(self, library, row):
        """Find and validate artwork for this one ROM in its adjacent gamelist.xml."""
        try:
            source = Path(row["source"]).resolve(strict=True)
            collection = source.parent.resolve(strict=True)
            source_reference = source.relative_to(collection)
            gamelist = (collection / "gamelist.xml").resolve(strict=True)
            gamelist.relative_to(collection)
            with gamelist.open("rb") as stream:
                xml_data = stream.read(MAX_GAMELIST_XML + 1)
            if len(xml_data) > MAX_GAMELIST_XML:
                raise ValueError("gamelist.xml exceeds the safe size limit")
            if re.search(br"<!\s*(?:DOCTYPE|ENTITY)\b", xml_data, re.IGNORECASE):
                raise ValueError("gamelist.xml uses unsupported entity declarations")
            root = ElementTree.fromstring(xml_data)
        except FileNotFoundError:
            return []
        except (OSError, RuntimeError, ValueError, ElementTree.ParseError):
            library.log("Local artwork", "Could not read this collection's gamelist.xml; checking online artwork.")
            return []

        records = []
        for entry in root.iter("game"):
            mapped_source = self._collection_reference_path(collection, entry.findtext("path"))
            if mapped_source != source_reference:
                continue
            image_path = self._resolve_collection_path(collection, entry.findtext("image"), strict=True)
            if image_path is None:
                library.log("Local artwork", "A gamelist artwork path was missing or outside the collection; it was skipped.")
                continue
            try:
                if not image_path.is_file() or image_path.stat().st_size > MAX_ART:
                    continue
                reader = QImageReader(str(image_path))
                reader.setDecideFormatFromContent(True)
                reader.setAutoTransform(True)
                size = reader.size()
                if (not size.isValid() or size.width() * size.height() > 40_000_000
                    or not reader.canRead()):
                    continue
                data = image_path.read_bytes()
                if not _image_suffix(data):
                    continue
                image = QImage.fromData(data)
                if image.isNull() or image.width() * image.height() > 40_000_000:
                    continue
            except (OSError, ValueError):
                continue
            title = (entry.findtext("name") or "").strip() or game_search_title(source.stem)
            stable = hashlib.sha256(str(image_path).encode("utf-8", "surrogatepass")
                                    + b"\0" + data).hexdigest()
            records.append(ArtworkMatch(
                title, "Local gamelist.xml", f"local-gamelist://{stable}",
                "", "Existing collection artwork", "Artwork from your collection", "",
                "Existing artwork from the selected collection",
                f"{Path(entry.findtext('path') or source.name).name} · local artwork",
                confident=False, local_image_data=data))
        if len(records) == 1:
            records[0].confident = True
        return records

    @staticmethod
    def _cached_libretro_index(library, cache_key, *, allow_stale=False):
        rows = library.rows("SELECT body,expires_at FROM artwork_cache WHERE cache_key=?", (cache_key,))
        if not rows:
            return None
        try:
            expires = datetime.fromisoformat(rows[0]["expires_at"])
            if expires.tzinfo is None:
                expires = expires.replace(tzinfo=timezone.utc)
            paths = json.loads(rows[0]["body"])
            if (not isinstance(paths, list) or not paths
                or any(not isinstance(path, str) for path in paths)):
                return None
        except (TypeError, ValueError, json.JSONDecodeError):
            return None
        now = datetime.now(timezone.utc)
        if expires > now:
            return paths, False
        fetched_at = expires - LIBRETRO_INDEX_TTL
        if allow_stale and now - fetched_at <= LIBRETRO_INDEX_STALE_LIMIT:
            return paths, True
        return None

    def _libretro_index(self, library, platform):
        repository = LIBRETRO_REPOS.get(platform)
        if not repository:
            return [], False
        cache_key = f"libretro:named-boxart-index:v1:{repository}"
        memory = self.libretro_indexes.get(cache_key)
        if memory and not memory[1]:
            return memory
        if memory and monotonic() < self.libretro_retry_after.get(cache_key, 0.0):
            return memory
        cached = self._cached_libretro_index(library, cache_key)
        if cached:
            self.libretro_indexes[cache_key] = cached
            return cached
        stale = self._cached_libretro_index(library, cache_key, allow_stale=True)
        repository_path = quote(repository.replace(" ", "_"), safe="_-.")
        url = ("https://api.github.com/repos/libretro-thumbnails/" + repository_path
               + "/git/trees/master?recursive=1")
        request = Request(url, headers={"User-Agent": USER_AGENT,
                                        "Accept": "application/vnd.github+json"})
        try:
            with self.direct.open(request, timeout=20) as response:
                data = response.read(MAX_LIBRETRO_INDEX + 1)
                encoding = (response.headers.get("Content-Encoding") or "").casefold()
                rate_remaining = response.headers.get("X-RateLimit-Remaining", "")
            if len(data) > MAX_LIBRETRO_INDEX:
                raise ValueError("The Libretro artwork index exceeded the safe size limit.")
            if encoding == "gzip":
                try:
                    with gzip.GzipFile(fileobj=BytesIO(data)) as stream:
                        data = stream.read(MAX_LIBRETRO_INDEX + 1)
                except (OSError, EOFError):
                    raise ValueError("Libretro returned an invalid compressed artwork index.") from None
                if len(data) > MAX_LIBRETRO_INDEX:
                    raise ValueError("The Libretro artwork index exceeded the safe size limit.")
            document = json.loads(data)
            if not isinstance(document, dict) or document.get("truncated") is not False:
                raise ValueError("Libretro returned a truncated or invalid artwork index.")
            tree = document.get("tree")
            if not isinstance(tree, list):
                raise ValueError("Libretro returned an invalid artwork index.")
            paths = []
            for entry in tree:
                if not isinstance(entry, dict) or entry.get("type") != "blob":
                    continue
                path = entry.get("path")
                if not isinstance(path, str) or not path.lower().endswith(".png"):
                    continue
                parts = PurePosixPath(path).parts
                if (len(parts) >= 2 and parts[0] == "Named_Boxarts"
                    and all(part not in {"", ".", ".."} for part in parts)):
                    paths.append(path)
            if not paths:
                raise ValueError("Libretro's index did not contain valid Named_Boxarts PNG files.")
            body = json.dumps(paths, ensure_ascii=False, separators=(",", ":"))
            expires_at = (datetime.now(timezone.utc) + LIBRETRO_INDEX_TTL).isoformat()
            library.cache_search(cache_key, body, expires_at)
            result = (paths, False)
            self.libretro_indexes[cache_key] = result
            self.libretro_retry_after.pop(cache_key, None)
            return result
        except HTTPError as error:
            status = error.code
            rate_remaining = error.headers.get("X-RateLimit-Remaining", "")
            error.close()
            if stale:
                self.libretro_indexes[cache_key] = stale
                self.libretro_retry_after[cache_key] = monotonic() + 300
                return stale
            if status in {403, 429}:
                if rate_remaining == "0":
                    raise ValueError("GitHub is rate-limiting artwork lookups. Try again later.") from None
                raise ValueError("GitHub denied the artwork index request. Try again later.") from None
            if status >= 500:
                raise ValueError("Libretro's artwork index is temporarily unavailable.") from None
            raise ValueError(f"Libretro's artwork index returned HTTP {status}.") from None
        except (OSError, URLError):
            if stale:
                self.libretro_indexes[cache_key] = stale
                self.libretro_retry_after[cache_key] = monotonic() + 300
                return stale
            raise ValueError("Libretro's artwork index is unavailable. Check your connection or search again later.") from None
        except (UnicodeDecodeError, json.JSONDecodeError, ValueError) as error:
            if stale:
                self.libretro_indexes[cache_key] = stale
                self.libretro_retry_after[cache_key] = monotonic() + 300
                return stale
            if isinstance(error, ValueError):
                raise
            raise ValueError("Libretro returned invalid artwork index data.") from None

    @staticmethod
    def _collection_region_rank(source_title, candidate_title):
        source_regions, candidate_regions = _game_regions(source_title), _game_regions(candidate_title)
        if source_regions:
            if candidate_regions == source_regions:
                return 0
            if candidate_regions and source_regions.issubset(candidate_regions):
                return 1
            if candidate_regions & source_regions:
                return 2
            return 20
        preferred = (
            frozenset({"usa", "europe"}), frozenset({"usa"}),
            frozenset({"world"}), frozenset({"europe"}),
            frozenset({"japan"}), frozenset(),
        )
        try:
            return preferred.index(candidate_regions)
        except ValueError:
            return len(preferred) + 1

    @staticmethod
    def _collection_edition_rank(title):
        # Prefer a base release over a revision/demo when names otherwise collide.
        return int(bool(re.search(r"\b(?:rev(?:ision)?|proto(?:type)?|beta|demo)\b",
                                  title, re.IGNORECASE)))

    def _libretro_matches(self, library, row, title, *, manual=False, platform=None,
                          region_hint=None):
        platform = platform or row["platform"]
        repository = LIBRETRO_REPOS.get(platform)
        if not repository or platform not in LIBRETRO_GAME_SYSTEMS:
            return []
        paths, stale = self._libretro_index(library, platform)
        region_hint = region_hint or title
        source_title = game_search_title(title)
        canonical = _canonical_game_title(source_title)
        basic_key = normalize_game_basic(source_title)
        improved_key = normalize_game_improved(source_title)
        indexed = [(path, Path(path).stem) for path in paths]
        candidates = [(path, name) for path, name in indexed
                      if _canonical_game_title(name) == canonical]
        stage = "canonical title"
        if not candidates and basic_key:
            candidates = [(path, name) for path, name in indexed
                          if normalize_game_basic(name) == basic_key]
            stage = "basic normalized title"
        if not candidates and improved_key:
            candidates = [(path, name) for path, name in indexed
                          if normalize_game_improved(name) == improved_key]
            stage = "improved normalized title"

        scores = {}
        if not candidates and manual and len(improved_key) >= 4:
            for path, name in indexed:
                key = normalize_game_improved(name)
                if not key:
                    continue
                score = SequenceMatcher(None, improved_key, key, autojunk=False).ratio()
                if score >= 0.58:
                    scores[path] = score
                    candidates.append((path, name))
            stage = "fuzzy title candidate"
        if not candidates:
            return []

        candidates.sort(key=lambda candidate: (
            self._collection_region_rank(region_hint, candidate[1]),
            self._collection_edition_rank(candidate[1]),
            -scores.get(candidate[0], 1.0), candidate[1].casefold(), candidate[0]))
        # Basic normalization intentionally preserves articles and all text
        # outside parenthesized release metadata. Improved-only matches can
        # therefore expose collisions (for example "A" vs "The") and will
        # remain review-only instead of being auto-selected.
        canonical_titles = {normalize_game_basic(name) for _, name in candidates}
        best_key = (
            self._collection_region_rank(region_hint, candidates[0][1]),
            self._collection_edition_rank(candidates[0][1]))
        best = [candidate for candidate in candidates if (
            self._collection_region_rank(region_hint, candidate[1]),
            self._collection_edition_rank(candidate[1])) == best_key]
        auto_select = (not manual and stage != "fuzzy title candidate"
                       and len(best) == 1 and len(canonical_titles) == 1
                       and best_key[0] < 20)
        if auto_select:
            candidates = best
        elif stage == "fuzzy title candidate":
            candidates = candidates[:12]
        else:
            candidates = candidates[:16]

        repo_path = quote(repository.replace(" ", "_"), safe="_-.")
        matches = []
        for path, name in candidates:
            image_url = ("https://raw.githubusercontent.com/libretro-thumbnails/" + repo_path
                         + "/master/" + quote(path, safe="/"))
            region = ", ".join(sorted(_game_regions(name))) or "region unspecified"
            score = scores.get(path)
            details = f"{stage} · {region}"
            if score is not None:
                details += f" · {score:.0%} name similarity; review before choosing"
            if stale:
                details += " · cached index used offline"
            matches.append(ArtworkMatch(
                name, "Libretro thumbnails", image_url,
                "https://github.com/libretro-thumbnails/" + repo_path,
                "Libretro thumbnail contributors", "Per-image rights vary",
                "https://github.com/libretro-thumbnails/libretro-thumbnails",
                "Libretro Named_Boxarts; original artwork rights remain with their owners",
                f"{repository} · {details}", image_url,
                confident=auto_select,))
        return matches

    def search(self, library, item_id, kind, query=None, *, year=None, skip_direct=False,
               allow_existing=False):
        row = library.item(item_id)
        if row["artwork"] and not allow_existing:
            return []
        if kind == "game":
            explicit_query = bool(query and str(query).strip())
            raw_title = str(query).strip() if explicit_query else Path(row["source"]).stem
            title = game_search_title(raw_title)
            platform = row["platform"]
            if not explicit_query:
                local = self._gamelist_matches(library, row)
                if local:
                    return local
            if skip_direct and not explicit_query:
                return []
            if platform == "arcade":
                if not explicit_query or ARCADE_SHORTNAME.fullmatch(title):
                    shortname = Path(row["source"]).stem if not explicit_query else title
                    try:
                        direct = self._arcadedb_matches(library, shortname)
                    except (OSError, ValueError, TypeError) as error:
                        raise ValueError("Arcade artwork lookup is temporarily unavailable. "
                                         "Check the connection or try again later.") from None
                    if direct:
                        if explicit_query:
                            for match in direct:
                                match.confident = False
                        return direct
                # Human-readable arcade searches use the Libretro arcade
                # artwork index only for cover identification. This does not
                # imply that an MAME ROM is compatible with FBNeo.
                return self._libretro_matches(library, row, title, manual=True,
                                              platform="arcade", region_hint=raw_title)
            return self._libretro_matches(library, row, title, manual=explicit_query,
                                          region_hint=raw_title)
        if kind == "movie":
            self.expire_tmdb_cache(library)
            title, inferred_year = media_title_year(query or row["title"])
            year = year or inferred_year
            return self._tmdb_matches(library, title, year)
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

    def _tmdb_matches(self, library, title, year=""):
        token = self.credentials.get("tmdb_api_read_token")
        if not token:
            raise ValueError("Movie poster search needs a TMDB API Read Access Token. Add it in Settings → Artwork providers; KiddOS stores it in your operating-system keyring.")
        if not title:
            return []
        headers = {"Authorization": f"Bearer {token}"}
        config = self._json(library, "tmdb:configuration", f"{TMDB}/configuration", 30 * 24 * 3600,
                            headers=headers)
        images = config.get("images", {}) if isinstance(config, dict) else {}
        base = str(images.get("secure_base_url") or "")
        sizes = images.get("poster_sizes") or []
        if not _safe_url(base) or (urlparse(base).hostname or "").casefold() != "image.tmdb.org":
            raise ValueError("TMDB did not provide a secure poster image address.")
        size = next((candidate for candidate in ("w500", "w342", "original") if candidate in sizes), "")
        if not size:
            raise ValueError("TMDB did not provide a supported poster size.")
        parameters = {"query": title, "include_adult": "false", "language": "en-US"}
        if year:
            parameters["primary_release_year"] = year
        url = f"{TMDB}/search/movie?{urlencode(parameters)}"
        cache_key = f"tmdb:movie:{normalize(title)}:{year or 'any'}"
        result = self._json(library, cache_key, url, 30 * 24 * 3600, headers=headers)
        matches = []
        exact = []
        for entry in result.get("results", []) if isinstance(result, dict) else []:
            if not isinstance(entry, dict):
                continue
            name = str(entry.get("title") or "").strip()
            poster = str(entry.get("poster_path") or "")
            released = str(entry.get("release_date") or "")[:4]
            if not name or normalize(name) != normalize(title) or not poster.startswith("/"):
                continue
            if year and released != str(year):
                continue
            poster = poster.lstrip("/")
            if ".." in poster.split("/"):
                continue
            exact.append((entry, name, released, f"{base.rstrip('/')}/{size}/{poster}"))
        for entry, name, released, image in exact[:6]:
            poster = entry["poster_path"]
            tmdb_id = entry.get("id")
            page = f"https://www.themoviedb.org/movie/{tmdb_id}" if isinstance(tmdb_id, int) else "https://www.themoviedb.org/"
            matches.append(ArtworkMatch(
                f"{name} ({released or 'year unknown'})", "TMDB", image, page,
                "The Movie Database", "TMDB terms apply", "https://www.themoviedb.org/api-terms-of-use",
                f"TMDB movie match · poster {poster}", f"The Movie Database · {released or 'year unknown'} · official poster",
                image, confident=bool(exact) and len(exact) == 1 and bool(year) and released == str(year)))
        return matches

    def _screenscraper_matches(self, library, title, platform):
        credentials = {name: self.credentials.get(name) or "" for name in (
            "screenscraper_devid", "screenscraper_devpassword",
            "screenscraper_user", "screenscraper_password")}
        if not credentials["screenscraper_devid"] or not credentials["screenscraper_devpassword"]:
            return []
        system_id = SCREENSCRAPER_SYSTEMS.get(platform)
        if not system_id or not title:
            return []
        params = {
            "devid": credentials["screenscraper_devid"],
            "devpassword": credentials["screenscraper_devpassword"],
            "softname": SCREENSCRAPER_SOFTNAME,
            "output": "json",
            "systemeid": str(system_id),
            "recherche": title,
        }
        if credentials["screenscraper_user"] and credentials["screenscraper_password"]:
            params.update(ssid=credentials["screenscraper_user"],
                          sspassword=credentials["screenscraper_password"])
        secret_fingerprint = hashlib.sha256("\0".join(credentials.values()).encode()).hexdigest()[:16]
        cache_key = f"screenscraper:{secret_fingerprint}:{system_id}:{normalize(title)}"
        url = SCREENSCRAPER + "?" + urlencode(params)
        result = self._json(library, cache_key, url, 6 * 3600)
        root = result.get("response", result) if isinstance(result, dict) else {}
        games = root.get("jeux", root.get("jeu", [])) if isinstance(root, dict) else []
        if isinstance(games, dict):
            games = games.get("jeu", [games])
        if not isinstance(games, list):
            return []
        matches = []
        for game in games:
            if not isinstance(game, dict):
                continue
            names = [str(game.get("nom") or "")]
            regional = game.get("noms")
            if isinstance(regional, dict):
                names.extend(str(value) for value in regional.values() if isinstance(value, str))
            elif isinstance(regional, list):
                for value in regional:
                    if isinstance(value, dict):
                        names.extend(str(part) for part in value.values() if isinstance(part, str))
            if not any(normalize(candidate) == normalize(title) for candidate in names):
                continue
            image_urls = self._screenscraper_media_urls(game.get("medias"))
            if not image_urls:
                continue
            game_id = game.get("id")
            label = next((candidate for candidate in names if normalize(candidate) == normalize(title)), title)
            page = f"https://www.screenscraper.fr/jeu/{game_id}" if str(game_id).isdigit() else "https://www.screenscraper.fr/"
            matches.append(ArtworkMatch(label, "ScreenScraper", image_urls[0], page,
                "ScreenScraper contributors", "ScreenScraper artwork terms apply", "https://www.screenscraper.fr/",
                "Exact title · box art preferred; authentic flyer fallback",
                "ScreenScraper game artwork", image_urls[0], confident=len(matches) == 0,
                fallback_urls=tuple(image_urls[1:])))
        # A result is only automatic when one exactly named title has a usable
        # box or flyer URL. Multiple regional editions remain parent-confirmed.
        if len(matches) == 1:
            matches[0].confident = True
        else:
            for match in matches:
                match.confident = False
        return matches[:6]

    @staticmethod
    def _screenscraper_media_urls(media):
        boxes, flyers = [], []
        preferred_regions = ("wor", "us", "eu", "fr", "jp")

        def walk(value):
            if isinstance(value, dict):
                for key, item in value.items():
                    key_lower = str(key).casefold()
                    if isinstance(item, str) and item.startswith("https://"):
                        if "boitier_2d" in key_lower or "box_2d" in key_lower:
                            boxes.append((key_lower, item))
                        elif "flyer" in key_lower:
                            flyers.append((key_lower, item))
                    else:
                        walk(item)
            elif isinstance(value, list):
                for item in value:
                    walk(item)
        walk(media)

        def ordered(entries):
            rank = {region: index for index, region in enumerate(preferred_regions)}
            entries.sort(key=lambda entry: min((rank[region] for region in preferred_regions
                                                if region in entry[0]), default=len(rank)))
            return [url for _, url in entries if _safe_url(url)
                    and (urlparse(url).hostname or "").casefold().endswith("screenscraper.fr")]
        return ordered(boxes) or ordered(flyers)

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
            if not exact:
                continue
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
                                     "MusicBrainz release ID · exact album release", confident=True)]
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

    def _download(self, url, *, limit=MAX_ART, archive=False):
        if not _safe_url(url):
            raise ValueError("Artwork provider returned an unsafe image URL.")
        host = (urlparse(url).hostname or "").lower()
        allowed = (host == "coverartarchive.org" or host.endswith(".coverartarchive.org")
                   or host == "raw.githubusercontent.com" or host == "static.tvmaze.com"
                   or host == "image.tmdb.org" or host == "api.screenscraper.fr"
                   or host.endswith(".screenscraper.fr") or host == "adb.arcadeitalia.net")
        if not allowed:
            raise ValueError("Artwork image host is not one of the selected providers.")
        opener = self.archive if archive else self.direct
        request = Request(url, headers={"User-Agent": USER_AGENT, "Accept": "*/*"})
        try:
            with opener.open(request, timeout=15) as response:
                mime = (response.headers.get("Content-Type") or "").split(";", 1)[0].lower()
                data = response.read(limit + 1)
        except HTTPError as error:
            status = error.code
            error.close()
            raise ValueError(f"Artwork image is unavailable (HTTP {status}).") from None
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
        match.preview_source_url = ""
        match.preview_data = b""
        if match.local_image_data:
            return self._preview_local_data(library, match)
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
                match.preview_source_url = url
                match.preview_data = data
                return match.preview_path
            except (OSError, ValueError) as error:
                last_error = error
            finally:
                if raw_path is not None:
                    raw_path.unlink(missing_ok=True)
        match.preview_error = (_preview_failure(last_error) if last_error else
                               "No artwork image was available to preview.")
        return ""

    @staticmethod
    def _preview_local_data(library, match):
        data = match.local_image_data
        raw_path = library.temp / f"art-preview-source-{uuid4().hex}{_image_suffix(data)}"
        try:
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
            preview = library.temp / f"art-preview-{uuid4().hex}.png"
            if image.isNull() or not image.save(str(preview), "PNG"):
                raise ValueError("KiddOS could not prepare this image preview.")
            match.preview_path = str(preview)
            match.preview_error = ""
            match.preview_source_url = match.image_url
            match.preview_data = data
            return match.preview_path
        except (OSError, ValueError) as error:
            match.preview_error = _preview_failure(error)
            return ""
        finally:
            raw_path.unlink(missing_ok=True)

    def apply(self, library, item_id, match, *, replace=False):
        if library.item(item_id)["artwork"] and not replace:
            return False
        last_error = None
        for url in (match.image_url, *match.fallback_urls):
            cached = library.cached_artwork(url)
            cache_is_fresh = True
            if cached and match.provider == "TMDB":
                try:
                    cached_at = datetime.fromisoformat(cached["cached_at"]).replace(tzinfo=timezone.utc)
                    cache_is_fresh = self._now() - cached_at < timedelta(days=150)
                except (TypeError, ValueError):
                    cache_is_fresh = False
            if cached and cache_is_fresh and (library.art / cached["artwork"]).is_file():
                if replace:
                    library.execute("DELETE FROM item_artwork_source WHERE item=?", (item_id,))
                library.execute("UPDATE item SET artwork=?,artwork_name=? WHERE id=?",
                                (cached["artwork"], match.provider, item_id))
                library.execute("INSERT OR IGNORE INTO item_artwork_source(item,source_url) VALUES (?,?)",
                                (item_id, url))
                match.image_url = url
                match.preview_source_url = ""
                match.preview_data = b""
                match.local_image_data = b""
                return True
            try:
                data = (match.preview_data if match.preview_source_url == url and match.preview_data
                        else match.local_image_data if url == match.image_url and match.local_image_data
                        else self._download(url, archive=match.provider == "Cover Art Archive"))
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
                match.preview_source_url = ""
                match.preview_data = b""
                match.local_image_data = b""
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
