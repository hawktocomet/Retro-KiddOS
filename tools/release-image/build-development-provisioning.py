#!/usr/bin/env python3
"""Stage private KiddOS development GAMES content and configuration seeds.

The package contains no operating-system image.  Its manifest pins the exact
content-free release image and template it accompanies, so development media
cannot be folded into a public release by this tool.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from gameplay_bezels import theme_runtime_filename


REPOSITORY = Path(__file__).resolve().parents[2]
WORKSPACE = REPOSITORY.parent / "Build-Workspace"
RELEASE_DIRECTORY = REPOSITORY / "build/factory-release/20261209-final-stabilization-aa217b0"
RELEASE_IMAGE_NAME = "kiddos-owned-boot-2026-12-07.img"
RELEASE_TEMPLATE_NAME = "GAMES.template.exfat"
GAMEPLAY_BEZEL_CATALOG = json.loads(
    (REPOSITORY / "design/kiddos-bezels/viewports.json").read_text(
        encoding="utf-8"))
REQUIRED_GAMES_RUNTIME_FILES = (
    ".kiddos/kiddos-ui",
    ".kiddos/retropixel-server",
    ".kiddos/wifi_helper.py",
    ".kiddos/cores/gambatte_libretro.so",
    ".kiddos-ui-assets/games.png",
    ".kiddos-ui-assets/movies.png",
    ".kiddos-ui-assets/music.png",
    ".kiddos-ui-assets/tv-shows.png",
    ".kiddos-ui-assets/kiddos-home-badge.png",
    ".kiddos-ui-assets/platform-icons.png",
    ".kiddos-ui-assets/kiddos-minimal-bezel.png",
) + tuple(
    f".kiddos-ui-assets/kiddos-bezel-{key}.png"
    for key in GAMEPLAY_BEZEL_CATALOG
) + tuple(
    f".kiddos-ui-assets/{theme_runtime_filename(key, theme_name)}"
    for key, definition in GAMEPLAY_BEZEL_CATALOG.items()
    for theme_name in definition.get("theme_assets", {})
)

SLOT_ITEMS = (
    "gb/Bubble Bobble.gb",
    "movies/Totoro.mp4",
    "music/Yoshis Island",
    "tvshows/Pokemon Master Journeys/Season 01",
)
HOME_TIMEZONE_SOURCE = REPOSITORY / "device/working-ui/defaults/home-timezone.conf"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def read_manifest(path: Path) -> dict[str, str]:
    fields: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if "=" in line:
            key, value = line.split("=", 1)
            fields[key] = value
    return fields


def require_regular_file(path: Path, label: str) -> Path:
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"{label} must be a regular, non-symlink file: {path}")
    return path


def verify_release(
    image: Path,
    template: Path,
    manifest_path: Path,
    runtime_inventory_path: Path,
) -> dict[str, object]:
    require_regular_file(image, "release image")
    require_regular_file(template, "release GAMES template")
    require_regular_file(runtime_inventory_path, "release GAMES runtime inventory")
    fields = read_manifest(manifest_path)
    image_hash = sha256(image)
    template_hash = sha256(template)
    if fields.get("image") != image.name or fields.get("image_sha256") != image_hash:
        raise ValueError("release image does not match its recorded manifest hash")
    if fields.get("games_template") != template.name or \
            fields.get("games_template_sha256") != template_hash:
        raise ValueError("release GAMES template does not match its recorded manifest hash")
    if fields.get("games_template_entertainment_content") != "included:false":
        raise ValueError("release GAMES template is not recorded as content-free")
    if fields.get("personal_media_or_network_credentials") != "included:false":
        raise ValueError("release image is not recorded as private-data-free")
    if fields.get("factory_wifi") != "disabled":
        raise ValueError("release image is not the approved factory default")
    runtime_inventory = json.loads(runtime_inventory_path.read_text(encoding="utf-8"))
    runtime_records = runtime_inventory.get("files", [])
    runtime_files = {
        record.get("path"): record.get("sha256")
        for record in runtime_records
        if isinstance(record, dict)
    }
    missing_runtime = sorted(set(REQUIRED_GAMES_RUNTIME_FILES) - runtime_files.keys())
    if missing_runtime:
        raise ValueError(
            "release GAMES runtime inventory is missing required files: " +
            ", ".join(missing_runtime)
        )
    return {
        "image": image.name,
        "image_sha256": image_hash,
        "image_bytes": str(image.stat().st_size),
        "games_template": template.name,
        "games_template_sha256": template_hash,
        "games_template_bytes": str(template.stat().st_size),
        "runtime_inventory": runtime_inventory_path.name,
        "runtime_inventory_sha256": sha256(runtime_inventory_path),
        "required_games_runtime_files": list(REQUIRED_GAMES_RUNTIME_FILES),
    }


def copy_file(source: Path, destination: Path, label: str) -> dict[str, object]:
    require_regular_file(source, label)
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination)
    os.chmod(destination, 0o644)
    return {
        "path": destination.as_posix(),
        "bytes": destination.stat().st_size,
        "sha256": sha256(destination),
    }


def render_slots() -> str:
    lines = ["KIDDOS_SLOTS_V1"]
    for item in SLOT_ITEMS:
        lines.append(json.dumps(item, ensure_ascii=False))
        lines.extend(['""'] * 3)
    return "\n".join(lines) + "\n"


def build_package(
    output: Path,
    release_image: Path,
    release_template: Path,
    release_manifest: Path,
    release_runtime_inventory: Path,
    rom: Path,
    game_artwork: Path,
    media_root: Path,
    repository: Path = REPOSITORY,
) -> dict[str, object]:
    output = output.resolve()
    repository = repository.resolve()
    if output == repository or repository in output.parents:
        raise ValueError("private development output must be outside the Git repository")
    if output.exists():
        raise ValueError(f"output already exists; choose a new private directory: {output}")

    release = verify_release(
        release_image, release_template, release_manifest,
        release_runtime_inventory,
    )
    rom = require_regular_file(rom, "Bubble Bobble ROM")
    game_artwork = require_regular_file(game_artwork, "Bubble Bobble artwork")
    media_root = media_root.resolve(strict=True)
    if not media_root.is_dir():
        raise ValueError("playback sample root must be a directory")

    sources = [
        (rom, "gb/Bubble Bobble.gb", "Bubble Bobble ROM"),
        (game_artwork, "gb/Bubble Bobble.png", "Bubble Bobble artwork"),
        (media_root / "movies/Totoro.mp4", "movies/Totoro.mp4", "Totoro movie"),
        (media_root / "movies/Totoro.png", "movies/Totoro.png", "Totoro poster"),
        (media_root / "music/Yoshis Island/101 Nintendo Mark.mp3",
         "music/Yoshis Island/101 Nintendo Mark.mp3", "Yoshi playlist track 1"),
        (media_root / "music/Yoshis Island/102 Story Music Box.mp3",
         "music/Yoshis Island/102 Story Music Box.mp3", "Yoshi playlist track 2"),
        (media_root / "music/Yoshis Island/cover.png",
         "music/Yoshis Island/cover.png", "Yoshi playlist artwork"),
        (media_root / "tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4",
         "tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4",
         "Pokemon TV episode"),
        (media_root / "tvshows/Pokemon Master Journeys/poster.png",
         "tvshows/Pokemon Master Journeys/poster.png", "Pokemon TV artwork"),
    ]

    output.mkdir(mode=0o700, parents=True)
    games = output / "development-GAMES"
    config = output / "development-STORAGE/.config/kiddos"
    games.mkdir(mode=0o755)
    config.mkdir(mode=0o700, parents=True)
    copied: list[dict[str, object]] = []
    try:
        for source, relative, label in sources:
            record = copy_file(source, games / relative, label)
            record["path"] = relative
            copied.append(record)

        slots = config / "slots.conf"
        slots.write_text(render_slots(), encoding="utf-8")
        os.chmod(slots, 0o600)
        experience = config / "experience.conf"
        experience.write_text(
            "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n",
            encoding="ascii",
        )
        os.chmod(experience, 0o600)
        home_timezone = config / "home-timezone.conf"
        copy_file(HOME_TIMEZONE_SOURCE, home_timezone, "Home timezone configuration")
        os.chmod(home_timezone, 0o600)
        configuration_files = [
            {"path": "development-STORAGE/.config/kiddos/slots.conf",
             "sha256": sha256(slots)},
            {"path": "development-STORAGE/.config/kiddos/experience.conf",
             "sha256": sha256(experience)},
            {"path": "development-STORAGE/.config/kiddos/home-timezone.conf",
             "sha256": sha256(home_timezone)},
        ]

        manifest: dict[str, object] = {
            "package": "KiddOS-private-development-provisioning-v1",
            "private_development_artifacts": True,
            "os_payload_included": False,
            "os_payload_is_exact_release_image": True,
            "release": release,
            "release_manifest_sha256": sha256(release_manifest),
            "development_content_root": "development-GAMES",
            "configuration_seed_root": "development-STORAGE/.config/kiddos",
            "slot_order": ["Games", "Movies", "Music", "TV Shows"],
            "direct_play_assignments": list(SLOT_ITEMS),
            "files": copied,
            "configuration_files": configuration_files,
            "private_media_in_release": False,
            "credentials_included": False,
        }
        manifest_path = output / "development-manifest.json"
        manifest_path.write_text(
            json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )
        os.chmod(manifest_path, 0o600)
        sums = output / "SHA256SUMS"
        sum_entries = [
            (record["sha256"], f"development-GAMES/{record['path']}")
            for record in copied
        ] + [(record["sha256"], record["path"])
             for record in configuration_files]
        sums.write_text("".join(f"{digest}  {path}\n"
                                for digest, path in sum_entries),
                        encoding="ascii")
        os.chmod(sums, 0o600)
        readme = output / "README.txt"
        readme.write_text(
            "KiddOS private development provisioning package\n\n"
            "The OS payload is not duplicated here. Provision a disposable test "
            "card with the exact content-free base image recorded in development-manifest.json. "
            "That image supplies the required GAMES runtime files listed in the "
            "manifest. Copy the contents of development-GAMES to the GAMES partition "
            "root and the three seed files from development-STORAGE/.config/kiddos "
            "to the matching STORAGE configuration directory.\n\n"
            "This package contains private test ROM and copyrighted sample media. "
            "Keep it in Build-Workspace and out of Git and public release artifacts.\n",
            encoding="utf-8",
        )
        os.chmod(readme, 0o600)
        validate_package(output, release)
        return manifest
    except Exception:
        # Preserve incomplete output for diagnosis; callers can inspect and
        # remove only this explicitly named private staging directory.
        raise


def validate_package(output: Path, release: dict[str, str]) -> None:
    games = output / "development-GAMES"
    config = output / "development-STORAGE/.config/kiddos"
    expected_files = {
        "gb/Bubble Bobble.gb", "gb/Bubble Bobble.png",
        "movies/Totoro.mp4", "movies/Totoro.png",
        "music/Yoshis Island/101 Nintendo Mark.mp3",
        "music/Yoshis Island/102 Story Music Box.mp3",
        "music/Yoshis Island/cover.png",
        "tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4",
        "tvshows/Pokemon Master Journeys/poster.png",
    }
    actual_files = {
        path.relative_to(games).as_posix() for path in games.rglob("*")
        if path.is_file() and not path.is_symlink()
    }
    if actual_files != expected_files:
        raise ValueError("development GAMES tree does not match the approved sample inventory")
    if any(path.is_symlink() for path in games.rglob("*")):
        raise ValueError("development GAMES tree contains a symlink")
    if (config / "slots.conf").read_text(encoding="utf-8") != render_slots():
        raise ValueError("development featured-item assignments are invalid")
    if (config / "experience.conf").read_text(encoding="ascii") != \
            "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n":
        raise ValueError("development experience configuration is invalid")
    if any(output.rglob(RELEASE_IMAGE_NAME)) or any(output.rglob(RELEASE_TEMPLATE_NAME)):
        raise ValueError("development package must reference, not duplicate, the release payload")
    if release.get("image_sha256", "") == "":
        raise ValueError("development package does not pin a release image")
    manifest = json.loads((output / "development-manifest.json").read_text(
        encoding="utf-8"))
    if manifest.get("os_payload_included") is not False or \
            manifest.get("release", {}).get("image_sha256") != release.get("image_sha256"):
        raise ValueError("development package OS payload does not match the pinned release")
    if manifest.get("release", {}).get("required_games_runtime_files") != \
            list(REQUIRED_GAMES_RUNTIME_FILES):
        raise ValueError("development package does not use the required release runtime inventory")
    for record in manifest.get("files", []):
        path = games / record["path"]
        if not path.is_file() or path.stat().st_size != record["bytes"] or \
                sha256(path) != record["sha256"]:
            raise ValueError(f"development sample failed content validation: {record['path']}")
    for record in manifest.get("configuration_files", []):
        path = output / record["path"]
        if not path.is_file() or sha256(path) != record["sha256"]:
            raise ValueError(f"development configuration seed failed validation: {record['path']}")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True,
                        help="new private output directory under Build-Workspace")
    parser.add_argument("--release-image", type=Path,
                        default=RELEASE_DIRECTORY / RELEASE_IMAGE_NAME)
    parser.add_argument("--release-template", type=Path,
                        default=RELEASE_DIRECTORY / RELEASE_TEMPLATE_NAME)
    parser.add_argument("--release-manifest", type=Path,
                        default=RELEASE_DIRECTORY / "manifest.txt")
    parser.add_argument("--release-runtime-inventory", type=Path,
                        default=RELEASE_DIRECTORY / "runtime-inventory.json")
    parser.add_argument("--rom", type=Path,
                        default=Path.home() / "Documents/ROMS/gb/Bubble Bobble.gb")
    parser.add_argument("--game-artwork", type=Path,
                        default=Path.home() / "Documents/KiddOS-Artwork-Test/gb/Bubble Bobble.png")
    parser.add_argument("--media-root", type=Path,
                        default=Path.home() / "KiddOS-Playback-Test")
    parser.add_argument("--build-workspace", type=Path, default=WORKSPACE)
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    output = args.output.resolve()
    workspace = args.build_workspace.resolve()
    if output != workspace and workspace not in output.parents:
        print("error: output must be inside the specified Build-Workspace", file=sys.stderr)
        return 2
    manifest = build_package(
        output, args.release_image, args.release_template, args.release_manifest,
        args.release_runtime_inventory, args.rom, args.game_artwork, args.media_root,
    )
    print(f"Development package: {output}")
    print(f"Pinned release SHA-256: {manifest['release']['image_sha256']}")
    print(f"Private sample files: {len(manifest['files'])}")
    print("OS payload copied: no (development uses the pinned release image)")
    print("Release content-free and development content separated: validated")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
