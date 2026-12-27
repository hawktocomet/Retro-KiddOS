# Retro KiddOS

Retro KiddOS is an offline, single-player entertainment frontend for the
FunnyPlaying Retro Pixel Pocket handheld. It provides game, movie, music
(including story/audiobook playlists), TV show, and PIN-protected Parent Center
workflows.

## Current development direction

`main` is the authoritative single-player development baseline.

The active product scope and future backlog are documented in
[`docs/CURRENT-PRODUCT-DIRECTION-2026-11-30.md`](docs/CURRENT-PRODUCT-DIRECTION-2026-11-30.md)
.

## Project boundaries

- KiddOS owns the handheld UI, content visibility, navigation, Parent Center,
  and playback behavior (`device/working-ui/`).
- The native ARM64 hardware service (`device/hardware-service/`) manages
  audio routing, volume, backlight brightness, and battery status.
- Factory tools (`tools/release-image/`) build and validate content-free
  owned-boot SD card images from explicitly supplied inputs.

## Host-side checks

The SDL2 application and its host regression suites are under
[`device/working-ui/`](device/working-ui/). Run the relevant
`run-*-tests.sh` suites from `device/working-ui/tests/`. Shared controls
and the hardware service have their own host tests under `device/shared/` and
`device/hardware-service/`.

The application build instructions and required external toolchain are in
[`device/working-ui/README.md`](device/working-ui/README.md). This repository
does not include the external sysroot or a complete firmware image.
The fresh-clone host commands and Green bring-up guide are in
[`docs/GREEN-DEVELOPMENT-GUIDE.md`](docs/GREEN-DEVELOPMENT-GUIDE.md).

## Quick image build and SD card flash

Build a first-boot-ready 8 GB owned-boot image from `main` and flash it to an SD card (with automatic host-side `GAMES` expansion for 32 GB+ cards):

    git pull origin main
    ./tools/release-image/build.sh
    ./tools/release-image/flash-sd.sh /path/to/output/kiddos-os.img /dev/mmcblk0

See [`tools/release-image/README.md`](tools/release-image/README.md) for host prerequisites and firmware input paths.

## Media Manager and in-place SD card updates

Use the desktop Media Manager (`python3 tools/kiddos_media_packager.py`) to convert and bundle games, movies, TV shows, and music/story playlists, load them onto any handheld SD card, and update existing KiddOS SD cards in place while preserving saves and watch progress:

    python3 tools/kiddos_media_packager.py

See [docs/MEDIA-MANAGER-GUIDE.md](docs/MEDIA-MANAGER-GUIDE.md) for full instructions.

## Media Manager and in-place SD card updates

Use the desktop Media Manager (`python3 tools/kiddos_media_packager.py`) to convert and bundle games, movies, TV shows, and music/story playlists, load them onto any handheld SD card, and update existing KiddOS SD cards in place while preserving saves and watch progress:

    python3 tools/kiddos_media_packager.py

See [docs/MEDIA-MANAGER-GUIDE.md](docs/MEDIA-MANAGER-GUIDE.md) for full instructions.

## Licensing and distribution

KiddOS source is GPL-3.0-or-later; see [`LICENSE`](LICENSE). Third-party
components and data have separate notices. A release artifact must not be
published until its complete source, asset, firmware, and redistribution
review is complete. See
[`docs/LICENSING-AND-DISTRIBUTION-STATUS.md`](docs/LICENSING-AND-DISTRIBUTION-STATUS.md).
