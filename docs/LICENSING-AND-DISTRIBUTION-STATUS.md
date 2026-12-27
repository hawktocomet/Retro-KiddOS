# Licensing and distribution status

This document summarizes the licenses and notices for source files and assets
present in the `Retro-KiddOS` repository.

## Project source and bundled icon notices

| Material | License and notice |
| --- | --- |
| KiddOS source (`device/`, `tools/`) | GNU General Public License v3.0 or later (`LICENSE`). |
| CC0 icons (`device/working-ui/assets/cc0-icons/`) | Creative Commons CC0 (`device/working-ui/assets/cc0-icons/LICENSE`). |
| Lucide icons (`device/working-ui/assets/lucide-icons/`) | ISC License (`device/working-ui/assets/lucide-icons/LICENSE`). |
| Tabler icons (`device/working-ui/assets/tabler-icons/`) | MIT License (`device/working-ui/assets/tabler-icons/LICENSE`). |

## External runtime and build dependencies

| Component | License | Notes |
| --- | --- | --- |
| SDL2, SDL2_image, SDL2_ttf | zlib License | Linked system libraries for `kiddos-ui`; not vendored in this repository. |
| Pillow, ImageMagick | HPND / Apache-2.0 | Host build tools used for boot splash preparation (`prepare-branding.sh`). |
| mpv and FFmpeg | GPL-2.0+ / LGPL-2.1+ | Invoked externally on the target device for movie, TV show, and music playback. |
| RetroArch and Gambatte | GPL-3.0 / GPL-2.0 | Invoked externally on the target device for game playback. |
| Stock firmware inputs | Vendor / mixed | Supplied externally by the user during image builds (`tools/release-image/build.sh`); not committed to git. |

## Distribution notes

- Source distributions must retain `LICENSE` and all third-party icon license files under `device/working-ui/assets/`.
- Owned-boot SD card images produced by `tools/release-image/build.sh` combine KiddOS binaries with user-supplied firmware inputs and should not be redistributed publicly without reviewing third-party firmware and emulator redistribution obligations.
