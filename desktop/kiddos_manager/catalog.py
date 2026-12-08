"""Classify ROMs and export collections using the native catalog layout."""
from dataclasses import dataclass
from pathlib import Path
import re
import zipfile

from .library import PLATFORMS, clean_name, digest
from .prepare import PROFILE

EPISODE = re.compile(r"(?:S\d{1,2}E|(?:^|[ ._-])E)(\d{1,3})(?!\d)", re.IGNORECASE)


@dataclass(frozen=True)
class WantedFile:
    source: Path
    checksum: str
    size: int


def episode_number(title):
    match = EPISODE.search(title)
    return int(match.group(1)) if match else None


def recognized_platform(header):
    if header.startswith(b"NES\x1a"):
        return "nes"
    logo = bytes.fromhex("CEED6666CC0D000B03730083000C000D")
    if len(header) >= 0x150 and header[0x104:0x114] == logo:
        checksum = (-sum(header[0x134:0x14D]) - 25) & 255
        if header[0x14D] == checksum:
            return "gbc" if header[0x143] in (0x80, 0xC0) else "gb"
    if len(header) >= 0xC0 and header[4:20] == b"\x24\xff\xae\x51\x69\x9a\xa2\x21\x3d\x84\x82\x0a\x84\xe4\x09\xad":
        if header[0xB2] == 0x96 and header[0xBD] == (-sum(header[0xA0:0xBD]) - 0x19) & 255:
            return "gba"
    if header[0x100:0x104] == b"SEGA":
        return "genesis"
    if header.startswith((b"COPYRIGHT BY SNK", b" LICENSED BY SNK")) and len(header) > 0x23:
        return "ngpc" if header[0x23] == 0x10 else "ngp"
    return None


def inspect_rom(library, item_id, confirmed=None):
    item = library.item(item_id)
    path = Path(item["source"])
    ext = path.suffix.lower()
    platform = confirmed or item["platform"]
    checked = None
    is_archive = ext in {".zip", ".7z"}
    if ext == ".zip":
        try:
            with zipfile.ZipFile(path) as archive:
                entries = [entry for entry in archive.infolist() if not entry.is_dir()]
                if len(entries) == 1 and 0 < entries[0].file_size <= 128 * 1024**2:
                    with archive.open(entries[0]) as stream:
                        checked = recognized_platform(stream.read(4096))
                    if checked and Path(entries[0].filename).suffix.lower() not in PLATFORMS[checked]:
                        checked = None
        except (zipfile.BadZipFile, RuntimeError, NotImplementedError) as error:
            raise ValueError(f"ROM archive cannot be read: {error}") from error
    elif not is_archive:
        with path.open("rb") as stream:
            checked = recognized_platform(stream.read(4096))
    platform = confirmed or checked or platform
    if confirmed and checked and confirmed != checked:
        raise ValueError(f"ROM header identifies {checked}; select the matching platform")
    if platform and ext not in PLATFORMS[platform]:
        raise ValueError(f"{ext} is not supported in {platform}")
    fingerprint = digest(path)
    status = "review"
    if platform == "arcade":
        message = "Arcade set requires the deployed FBNeo revision, matching DAT, and dependencies."
    elif checked or (confirmed and not is_archive):
        status = "candidate"
        message = ("Platform verified from the ROM header." if checked else
                   "Platform confirmed manually. Validate gameplay on KiddOS.")
    else:
        message = "Platform or archive contents need review. Use a recognized cartridge image."
    duplicates = library.rows("SELECT id FROM item WHERE kind='game' AND fingerprint=? AND id<>?",
                              (fingerprint, item_id))
    if duplicates:
        message += " Duplicate ROM bytes are already in the library."
        if not confirmed:
            status = "review"
    library.execute("""UPDATE item SET platform=?, fingerprint=?, output_hash=?, status=?,detail=?
                       WHERE id=?""", (platform, fingerprint, fingerprint, status, message, item_id))
    return checked if status == "candidate" else None


def build_export(library, device):
    """Return the full collection's expected files, or reject an incomplete collection."""
    wanted = {}
    compared = {}
    errors = []

    def add(relative, source, checksum=None):
        if not source.is_file():
            raise ValueError(f"Missing file for {relative}")
        actual = digest(source)
        if checksum and checksum != actual:
            raise ValueError(f"Changed file for {relative}. Retry preparation.")
        entry = WantedFile(source, actual, source.stat().st_size)
        key = relative.casefold()
        if key in compared:
            if compared[key] != relative or wanted[relative].checksum != actual:
                raise ValueError(f"Export filename collision at {relative}")
            return
        compared[key] = relative
        wanted[relative] = entry

    def artwork(row):
        if not row["artwork"]:
            raise ValueError(f'Artwork is required for {row["title"]}')
        return library.art / row["artwork"]

    def media(row):
        if row["status"] != "candidate" or not row["output_hash"]:
            raise ValueError(f'{row["title"]} needs preparation or review')
        source = Path(row["source"])
        if row["kind"] != "game" and row["profile"] != PROFILE:
            raise ValueError(f'Outdated preparation profile for {row["title"]}')
        source_exists = source.is_file()
        if not row["prepared"] and not source_exists:
            raise ValueError(f'Source location is unavailable for {row["title"]}. Reconnect the network share or drive and retry.')
        if source_exists and digest(source) != row["fingerprint"]:
            raise ValueError(f'Original changed for {row["title"]}. Retry preparation.')
        if row["prepared"]:
            return library.cache / row["prepared"]
        return source

    seen_items = set()
    for row in library.assigned(device):
        try:
            name = clean_name(row["title"])
            kind = row["kind"]
            if kind in ("game", "movie"):
                source = media(row)
                platform = row["platform"]
                if kind == "game" and platform not in PLATFORMS:
                    raise ValueError(f'Unknown platform for {row["title"]}')
                prefix = f"{platform if kind == 'game' else 'movies'}/{name}"
                key = prefix.casefold()
                if key in seen_items:
                    raise ValueError(f"Two items share the export title {name}")
                seen_items.add(key)
                add(prefix + source.suffix.lower(), source, row["output_hash"])
                art = artwork(row)
                add(prefix + ".png", art, art.stem)
                continue
            members = library.members(row["id"])
            if not members:
                raise ValueError(f'{row["title"]} is empty')
            if kind == "playlist":
                prefix = f"music/{name}"
                poster = f"{prefix}/cover.png"
            else:
                show = clean_name(row["group_name"])
                season_number = row["number"]
                prefix = f"tvshows/{show}/Season {season_number:02d}"
                poster = f"tvshows/{show}/poster.png"
            if prefix.casefold() in seen_items:
                raise ValueError(f"Conflicting collection folder {prefix}")
            seen_items.add(prefix.casefold())
            art = artwork(row)
            add(poster, art, art.stem)
            numbers = [episode_number(member["title"]) for member in members]
            use_episode_numbers = (all(number is not None for number in numbers)
                                   and sorted(set(numbers)) == numbers)
            for index, member in enumerate(members, 1):
                source = media(member)
                title = clean_name(member["title"])
                if kind == "playlist":
                    width = max(4, len(str(len(members))))
                    filename = f"{index:0{width}d} - {title}{source.suffix.lower()}"
                else:
                    number = numbers[index - 1] if use_episode_numbers else index
                    width = 3 if max(len(members), *(n or 0 for n in numbers)) > 99 else 2
                    filename = f"{show} - S{season_number:02d}E{number:0{width}d} - {title}{source.suffix.lower()}"
                relative = f"{prefix}/{filename}"
                add(relative, source, member["output_hash"])
                if kind == "playlist" and member["artwork"]:
                    art = artwork(member)
                    add(relative + ".cover.png", art, art.stem)
        except (OSError, ValueError) as error:
            errors.append(str(error))
    if errors:
        raise ValueError("\n".join(errors))
    return wanted
