"""Cross-platform, user-triggered metadata and artwork providers.

The module performs bounded HTTPS requests only. Source media is never sent
to a provider; searches contain only titles, years, platform names, and
MusicBrainz identifiers already present in local tags.
"""
from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone
import gzip
from io import BytesIO
import json
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from threading import Lock
from time import monotonic, sleep
from urllib.error import HTTPError, URLError
from urllib.parse import quote, urlencode, urlparse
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
MAX_ART = 8 * 1024 * 1024
MAX_PREVIEW = 2 * 1024 * 1024
MUSICBRAINZ = "https://musicbrainz.org/ws/2/release/"
TVMAZE = "https://api.tvmaze.com"
TMDB = "https://api.themoviedb.org/3"
SCREENSCRAPER = "https://api.screenscraper.fr/api2/jeuRecherche.php"
SCREENSCRAPER_API_ROOT = "https://api.screenscraper.fr/api2/"
SCREENSCRAPER_SOFTNAME = "KiddOS Media Manager"
ARCADEDB = "https://adb.arcadeitalia.net/service_scraper.php"

SKYSCRAPER_PLATFORMS = {
    "gb": "gb", "gbc": "gbc", "gba": "gba", "nes": "nes",
    "snes": "snes", "genesis": "megadrive", "ngp": "ngp",
    "ngpc": "ngpc", "arcade": "fba",
}

SCREENSCRAPER_SYSTEMS = {
    "arcade": 75, "nes": 3, "gb": 9, "gbc": 10, "gba": 12,
    "snes": 4, "genesis": 1, "ngp": 25, "ngpc": 82,
}

# Short ROM names have no useful spelling information. These aliases come
# from the MAME game list and are kept here for machines without a local MAME
# installation; other names are resolved by MAME or ScreenScraper metadata.
ARCADE_TITLES = {
    "bublbobl": "Bubble Bobble (Japan, Ver 0.1)",
    "twinbee": "TwinBee (ROM version)",
    "tmnt": "Teenage Mutant Ninja Turtles (World 4 Players, version X)",
    "sailormn": "Pretty Soldier Sailor Moon (ver. 95_03_22B, Europe)",
}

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
    def __init__(self, opener=None, archive_opener=None, credential_store=None,
                 skyscraper_executable=None):
        self.direct = opener or build_opener(_SameHostRedirect())
        self.archive = archive_opener or build_opener(_ArchiveRedirect())
        self.credentials = credential_store or CredentialStore()
        self.musicbrainz_retry_at = 0.0
        self.arcadedb_lock = Lock()
        self.skyscraper_executable = self._find_skyscraper(skyscraper_executable)

    @staticmethod
    def _find_skyscraper(configured=None):
        """Resolve an optional Skyscraper executable without fixed install paths."""
        configured = configured or os.environ.get("KIDDOS_SKYSCRAPER")
        if configured:
            candidate = Path(configured).expanduser()
            if candidate.is_file():
                return str(candidate)
            return shutil.which(str(configured))
        for name in ("Skyscraper", "skyscraper", "Skyscraper.exe"):
            executable = shutil.which(name)
            if executable:
                return executable
        return None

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

    def _skyscraper_matches(self, library, row, title, *, corrected=False):
        """Run one optional Skyscraper lookup in a disposable isolated cache."""
        executable = self.skyscraper_executable
        platform = row["platform"]
        mapped = SKYSCRAPER_PLATFORMS.get(platform)
        source = Path(row["source"])
        if not executable or not mapped or not source.is_file():
            return []
        module = "arcadedb" if platform == "arcade" else "thegamesdb"
        try:
            with TemporaryDirectory(prefix="artwork-skyscraper-", dir=library.temp) as name:
                root = Path(name)
                config = root / "config.ini"
                config.write_text("", encoding="utf-8")
                cache = root / "cache"
                cache.mkdir()
                env = os.environ.copy()
                env["NO_COLOR"] = "1"
                env["XDG_CONFIG_HOME"] = str(root / "xdg-config")
                env["XDG_CACHE_HOME"] = str(root / "xdg-cache")
                env["XDG_DATA_HOME"] = str(root / "xdg-data")
                if os.name == "nt":
                    env["APPDATA"] = str(root / "appdata")
                    env["LOCALAPPDATA"] = str(root / "localappdata")
                    env["USERPROFILE"] = str(root / "profile")
                command = [executable, "-p", mapped, "-s", module, "--refresh",
                           "--stderr", "-t", "1", "-m", "45", "-c", str(config),
                           "-d", str(cache), "-i", str(source.parent)]
                if corrected and title:
                    command.extend(["--query", title])
                command.append(str(source))
                result = subprocess.run(command, cwd=root, env=env,
                                        capture_output=True, text=True,
                                        timeout=45, check=False)
                if result.returncode != 0:
                    return []
                return self._read_skyscraper_result(cache, source, mapped, module,
                                                     result.stdout)
        except (OSError, subprocess.SubprocessError, UnicodeError, ValueError):
            return []

    @staticmethod
    def _read_skyscraper_result(cache, source, platform, module, output):
        """Read only the selected ROM's cached cover, never its source file."""
        cache = cache.resolve()
        quickids, resources = cache / "quickid.xml", cache / "db.xml"
        if (not quickids.is_file() or not resources.is_file()
            or quickids.stat().st_size > 2 * 1024 * 1024
            or resources.stat().st_size > 8 * 1024 * 1024):
            return []
        target = os.path.normcase(str(source.resolve()))
        try:
            quick_root = ElementTree.parse(quickids).getroot()
            entry = next((node for node in quick_root.findall("quickid")
                          if os.path.normcase(str(Path(node.get("filepath", "")).resolve())) == target), None)
            if entry is None or not entry.get("id"):
                return []
            identifier = entry.get("id")
            data_root = ElementTree.parse(resources).getroot()
        except (OSError, ElementTree.ParseError, ValueError):
            return []
        values = {}
        for node in data_root.findall("resource"):
            if node.get("id") == identifier:
                values.setdefault(node.get("type", ""), node.text or "")
        title, relative = values.get("title", "").strip(), values.get("cover", "").strip()
        if not title or not relative:
            return []
        artwork = (cache / relative).resolve()
        try:
            artwork.relative_to(cache)
        except ValueError:
            return []
        if not artwork.is_file() or artwork.stat().st_size > MAX_ART:
            return []
        data = artwork.read_bytes()
        if not _image_suffix(data):
            return []
        reader = QImageReader(str(artwork))
        reader.setDecideFormatFromContent(True)
        size = reader.size()
        if (not size.isValid() or size.width() * size.height() > 40_000_000
            or not reader.canRead()):
            return []
        score = re.search(r"Search match:\s*(\d{1,3})\s*%", output or "", re.IGNORECASE)
        confident = bool(score and int(score.group(1)) == 100)
        release, publisher = values.get("releasedate", "").strip(), values.get("publisher", "").strip()
        parts = [part for part in ((release[:4] if release else ""), publisher, "box artwork") if part]
        image_key = hashlib.sha256(module.encode() + b"\0" + platform.encode()
                                   + b"\0" + data).hexdigest()
        return [ArtworkMatch(
            title, f"Skyscraper · {module}", f"skyscraper://{module}/{image_key}",
            "https://gemba.github.io/skyscraper/", "Skyscraper metadata provider",
            "Provider artwork rights apply", "https://gemba.github.io/skyscraper/",
            f"Cover match from {module}", " · ".join(parts),
            confident=confident, local_image_data=data)]

    def search(self, library, item_id, kind, query=None, *, year=None, skip_direct=False,
               allow_existing=False):
        row = library.item(item_id)
        if row["artwork"] and not allow_existing:
            return []
        if kind == "game":
            explicit_query = bool(query and str(query).strip())
            title = game_search_title(query if explicit_query else Path(row["source"]).stem)
            arcade_error = ""
            if not explicit_query:
                title = self._arcade_title(row, title)
                if not skip_direct:
                    if row["platform"] == "arcade":
                        try:
                            direct = self._arcadedb_matches(library, Path(row["source"]).stem)
                        except (OSError, ValueError, TypeError) as error:
                            arcade_error = str(error)
                            direct = []
                        if direct:
                            return direct
                    else:
                        direct = self._libretro_match(row, title)
                        if direct:
                            return [direct]
            matches = self._skyscraper_matches(library, row, title, corrected=explicit_query)
            if matches:
                return matches
            # ScreenScraper remains an optional configured fallback. Neither
            # console nor arcade artwork requires its developer credentials.
            matches = self._screenscraper_matches(library, title, row["platform"])
            if matches:
                return matches
            if arcade_error:
                raise ValueError("Arcade artwork lookup is temporarily unavailable. "
                                 "Check the connection or retry later.") from None
            return []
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

    def _libretro_match(self, row, title):
        platform = row["platform"]
        system = LIBRETRO_REPOS.get(platform)
        if not system:
            return None
        source_stem = Path(row["source"]).stem
        # Console paths may use exact imported basenames. Arcade paths require
        # a resolved human title so a short ROM slug can never select a
        # coincidentally named unrelated image.
        clean = INVALID_THUMBNAIL.sub("_", title).strip()
        source_name = source_stem + ".png"
        title_names = [clean + ".png"] if clean else []
        if platform == "arcade":
            alias = ARCADE_TITLES.get(source_stem.casefold(), "")
            alias_name = INVALID_THUMBNAIL.sub("_", alias).strip() + ".png" if alias else ""
            if normalize(title) == normalize(source_stem) and not alias:
                return None
            title_names.extend([alias_name] if alias_name else [])
            names = list(dict.fromkeys(title_names))
        else:
            names = [source_name, *title_names]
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
                            ("Arcade box art · resolved ROM title" if platform == "arcade"
                             else f"{system} · exact ROM filename"), urls[0], confident=True,
                            fallback_urls=urls[1:])

    @staticmethod
    def _arcade_title(row, title):
        if row["platform"] != "arcade":
            return title
        shortname = Path(row["source"]).stem
        if not ARCADE_SHORTNAME.fullmatch(shortname):
            return title
        executable = shutil.which("mame") or shutil.which("mame.exe")
        if executable:
            try:
                result = subprocess.run([executable, "-listfull", shortname], capture_output=True,
                                        text=True, timeout=4, check=False)
            except (OSError, subprocess.TimeoutExpired):
                result = None
            if result and result.returncode == 0:
                for line in result.stdout.splitlines():
                    match = re.match(r"^\s*" + re.escape(shortname) + r"\s+\"?(.+?)\"?\s*$", line)
                    if match and match.group(1).strip().casefold() != shortname.casefold():
                        return match.group(1).strip()[:200]
        if shortname.casefold() in ARCADE_TITLES:
            return ARCADE_TITLES[shortname.casefold()]
        return title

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
