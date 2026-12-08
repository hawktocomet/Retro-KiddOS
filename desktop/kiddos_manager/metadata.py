"""Small, deterministic metadata helpers kept independent of provider access."""
from pathlib import Path
import re
from urllib.parse import quote
from uuid import UUID
from xml.etree import ElementTree

YEAR = re.compile(r"^(.+?)[ ._-]*\s*[\[(]?((?:18|19|20)\d{2})[\])]\s*$")
POSTER = re.compile(r"/[A-Za-z0-9_-]{1,120}\.(jpg|png)\Z")
REGION = re.compile(r"\((?:USA|Europe|Japan|World|Canada|Australia|Asia|Korea|Brazil)(?:, [A-Za-z]+)*\)")
SEASON = re.compile(r"(?i)(?:^|[ ._-])(?:season[ ._-]*|s)(\d{1,2})(?=$|[ ._-]|e\d)")
LIBRETRO_SYSTEMS = {
    "gb": "Nintendo - Game Boy", "gbc": "Nintendo - Game Boy Color",
    "gba": "Nintendo - Game Boy Advance", "nes": "Nintendo - Nintendo Entertainment System",
    "snes": "Nintendo - Super Nintendo Entertainment System",
    "genesis": "Sega - Mega Drive - Genesis", "ngp": "SNK - Neo Geo Pocket",
    "ngpc": "SNK - Neo Geo Pocket Color",
}


def local_title(path):
    sidecar = path.with_suffix(".nfo")
    if not sidecar.is_file():
        return None
    with sidecar.open("rb") as stream:
        data = stream.read(128 * 1024 + 1)
    if len(data) > 128 * 1024 or b"<!" in data:
        raise ValueError("Unsupported metadata sidecar")
    try:
        root = ElementTree.fromstring(data)
    except ElementTree.ParseError as error:
        raise ValueError("Invalid metadata sidecar") from error
    title = root.findtext("title", "").strip()
    return title[:200] or None


def normalize(title):
    return " ".join(re.findall(r"[^\W_]+", title.casefold()))


def infer_season_details(folder):
    """Infer editable show/season defaults from a selected season folder name."""
    folder = Path(folder)
    name = folder.name.replace("_", " ").replace(".", " ")
    match = SEASON.search(name)
    if match:
        show = name[:match.start()].strip(" ._-") or folder.parent.name
        return show, int(match.group(1))
    return name.strip(), 1


def matching_poster(results, query, year, kind):
    """Legacy pure matcher retained for database fixtures and compatibility."""
    if not isinstance(results, list):
        return None
    title_key, date_key = ("title", "release_date") if kind == "movie" else ("name", "first_air_date")
    hits = [entry for entry in results if isinstance(entry, dict)
            and isinstance(entry.get(title_key), str) and isinstance(entry.get(date_key), str)
            and normalize(entry[title_key]) == normalize(query)
            and (entry.get(date_key) or "")[:4] == year]
    if (len(hits) != 1 or not isinstance(hits[0].get("poster_path"), str)
        or not POSTER.fullmatch(hits[0]["poster_path"])):
        return None
    return hits[0]["poster_path"]


def release_cover_url(tags):
    """Return a Cover Art Archive URL only for a valid locally tagged release ID."""
    for key, value in tags.items():
        if key.replace("_", " ").casefold() in {"musicbrainz albumid", "musicbrainz album id",
                                                "musicbrainz release id"}:
            try:
                return f"https://coverartarchive.org/release/{UUID(value)}/front-500"
            except (ValueError, TypeError, AttributeError):
                continue
    return None


def boxart_url(platform, title):
    """Build the documented Libretro asset URL for a structured cartridge title."""
    system = LIBRETRO_SYSTEMS.get(platform)
    if not system or len(title) > 150 or not REGION.search(title):
        return None
    filename = re.sub(r'[&*/:`<>?\\|]', "_", title) + ".png"
    repository = system.replace(" ", "_")
    return ("https://raw.githubusercontent.com/libretro-thumbnails/" + quote(repository, safe="_")
            + "/master/Named_Boxarts/" + quote(filename, safe=""))
