# Licensing and distribution status

Status reviewed: 2026-12-13 against KiddOS `main` at
`370a5802ef9143735f533997e2cdda52801034b0`. This is an engineering inventory,
not a legal opinion. Issue #11 tracks closure. No new release artifact is
cleared by this review.

## Project source and notices already present

| Material | Finding | Handling |
| --- | --- | --- |
| KiddOS source | Root `LICENSE` grants GPL-3.0-or-later; it includes a project preamble. | Keep the complete license and copyright notices with source distributions. |
| Foundation | Separate repository, separately licensed GPL-3.0 project. | Keep it independent; do not treat its source or binaries as part of a KiddOS distribution without a separate inventory. |
| CC0 icons | `device/working-ui/assets/cc0-icons/LICENSE` identifies the icon set as CC0. | Preserve the notice and source attribution with the asset directory. |
| Lucide icons | `device/working-ui/assets/lucide-icons/LICENSE` identifies ISC terms. | Preserve its license and copyright notice. Upstream: [Lucide license](https://github.com/lucide-icons/lucide/blob/main/LICENSE). |
| Tabler icons | `device/working-ui/assets/tabler-icons/LICENSE` identifies MIT terms. | Preserve its license and copyright notice. Upstream: [Tabler license](https://github.com/tabler/tabler-icons/blob/main/LICENSE). |
| Game Assistance cheat data | `device/working-ui/cheat-data/` includes upstream `libretro/libretro-database` revision `349eee8f742f3990570f210b2f15da7614acab88`, generated catalog digest `9c0cd76b83e4e2b786d56c192d5a4a16e3657964a603d2b7dea3383a6589dd58`, 6,070 records, and CC BY-SA 4.0 license/attribution notices. The package contains cheat data, not ROMs. | Keep the license and `NOTICE.md` beside every allowed copy. Preserve attribution and applicable share-alike terms. Review the exact derived database contents before redistributing. License: [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). |

These identified notices are already in the source tree; no replacement notice
was added. Do not separate a data or icon payload from its notice.

## Dependencies and external runtime components

| Component | Repository evidence and license finding | Distribution status |
| --- | --- | --- |
| SDL2, SDL2_image, SDL2_ttf | Required system libraries for the host UI build; not vendored in this tree. The upstream SDL licensing page identifies the SDL 2 family as zlib-licensed. | Record the exact linked library versions and package notices for each binary target. This host build does not establish a device image's linked libraries. [SDL license information](https://www.libsdl.org/license.php). |
| Pillow | Python image library used by host CI/catalog tooling, not linked into the UI. CI installs the distro package. Upstream uses the HPND license. | Keep as a build/CI dependency; inventory the exact package in a release SBOM if tooling is redistributed. [Pillow license](https://github.com/python-pillow/Pillow/blob/main/LICENSE). |
| mpv and FFmpeg | External playback/test tools, not bundled in the current source tree. mpv's default license is GPL-2.0-or-later; its build can use an LGPL configuration. FFmpeg is LGPL-2.1-or-later by default, with optional GPL components depending on build flags. | The versions and build flags of any deployed copy are not established. Do not include either binary in a package/image until its exact build configuration, notices, and source obligations are recorded. [mpv project](https://github.com/mpv-player/mpv), [FFmpeg legal information](https://www.ffmpeg.org/legal.html). |
| RetroArch and Gambatte | Factory/runtime references identify these external emulator components; their binaries, versions, build flags, and exact source revisions are not included in the current source inventory. RetroArch is GPL-3.0; Gambatte is GPL-2.0. | Treat any factory-supplied core or frontend as an unresolved binary/source match. Provide exact corresponding source and notices for any allowed redistribution. [RetroArch](https://github.com/libretro/RetroArch), [Gambatte documentation](https://docs.libretro.com/library/gambatte/). |
| Media Manager Python packaging pins | `requirements.txt` pins altgraph 0.17.5 (MIT), packaging 26.4 (Apache-2.0 OR BSD-2-Clause), pefile 2024.8.26 (MIT), PyInstaller 6.22.3 (GPL-2.0 with its bootloader exception), pyinstaller-hooks-contrib 2026.10 (mixed Apache-2.0/GPL-2.0 content), pywin32-ctypes 0.2.3 (BSD-3-Clause), and setuptools 84.2.1 (MIT). These are packaging/tool dependencies, not a reviewed application bundle. | Include the exact licenses and notices required by each component in any Media Manager package. Hooks and generated binaries need file-level/package-output inspection. No Media Manager package was authorized or published in this work. |
| Phase 5A Qt packaging | `tools/phase5a/requirements-package.txt` pins PySide6_Essentials and shiboken6 6.12.1. Qt for Python package metadata lists LGPLv3, GPLv2, GPLv3, or commercial licensing options; which terms are satisfied depends on the package, selected modules, and distribution method. See the [pinned PySide6 Essentials 6.12.1 license metadata](https://pypi.org/project/PySide6-Essentials/6.12.1/). | The actual Windows/Arch bundles, Qt plugins, module set, selected license path, and required notices/source offers have not been audited. Do not redistribute a Media Manager package until that package-level review is complete. [Qt for Python licensing](https://doc.qt.io/qtforpython-6/). |
| FFmpeg test/probe package | Phase 5A documentation describes an external Gyan FFmpeg 9.1 Essentials x64 archive with a pinned test/probe ZIP digest. No such archive is bundled in this source tree. Its license depends on the actual build configuration. | Keep it as an external test input; do not copy it into a release package without build-flag and notice review. |

The desktop package pins above are the repository's declared pins, not proof
that those exact wheels were resolved into or shipped in an application. A
release SBOM must enumerate the actual package files, transitive dependencies,
platform-specific Qt plugins, and bundled licenses. PyInstaller documents its
GPL exception and bundled-license handling in its
[license documentation](https://www.pyinstaller.org/en/stable/license.html).

## Assets, fonts, firmware, and binaries

| Material | Finding | Blocker |
| --- | --- | --- |
| Artwork and bezels | The tree has 106 PNG and 6 SVG assets. The bezel source manifest records byte identity with an owner-supplied asset-pack archive, but does not establish the owner's rights or a redistribution license for every image. Game-associated artwork may have separate rights. | No blanket license is established. Verify creator/provider and redistribution permission per asset. Do not add private content, unlicensed cover art, or unreviewed asset packs to a release artifact. |
| Fonts | No TTF, OTF, or WOFF font file is tracked. Documentation refers to a Cabin font from stock firmware; the exact installed file/version and its license have not been identified. Upstream Cabin's SIL OFL does not establish the license of an unknown firmware copy. | Identify the actual font and its source. Include its matching license and required font notices before redistribution. |
| Firmware and vendor inputs | The repository contains scripts, service files, patches, and build instructions, but no complete root filesystem, kernel image, or vendor-module set. Factory/image workflows accept separately supplied stock firmware, kernel, and vendor inputs. Their redistribution rights and complete license notices are not established. | Keep full images and vendor-derived payloads unpublished. A content-free image still needs a complete firmware/vendor license review and corresponding-source plan. Prefer a builder that consumes owner-supplied inputs where possible. |
| Tracked ARM64 service binary | `device/hardware-service/build/retropixel-server` is a tracked ARM64 ELF alongside C++ source and a Makefile. A clean rebuild with the available AArch64 compiler did not match the tracked executable. Exact compiler, flags, linked inputs, and source-to-binary identity remain unverified. | Do not use it as a release binary or image input until its source/build provenance and license notices are matched. Keep the source and existing history intact during investigation. |
| Generated/packaged outputs | No firmware image or release package was created in this review. The tracked cheat catalog is the only reviewed bundled data payload. | Do not publish a factory image, emulator/core bundle, Media Manager package, or binary release until the contents, notices, corresponding source, and every asset's rights are cleared. |

## Source publication versus binary and image redistribution

The GPL notice permits source publication under its terms; it does not grant
rights to third-party artwork, firmware, fonts, emulator binaries, or other
assets. A source archive must retain the KiddOS license, copyright notices,
third-party notices, and any allowed CC BY-SA data notices. Every source
snapshot should also be scanned for private content and unlicensed assets.

Application binaries and Media Manager packages require an inventory of the
exact linked/bundled components, license texts, notices, selected Qt/FFmpeg
license paths, and any required corresponding-source delivery or offer.
A factory image adds firmware, kernel, bootloader, vendor modules, fonts,
emulator frontends/cores, and other supplied inputs; those are separate
redistribution decisions. “Content-free” does not itself clear those rights.

Issue #11 remains open. No notice was invented for an asset whose rights are
unknown. The release gate stays closed for questionable artwork, the unknown
font, emulator/runtime binaries, the tracked service ELF, desktop packages,
and firmware/vendor payloads until exact contents and applicable obligations
are verified.
Some artwork and the tracked service ELF are already present in the existing
public source tree. This review neither removes their history nor clears them
for inclusion in a new source archive or any binary/image release.
