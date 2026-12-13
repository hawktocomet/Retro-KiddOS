# Handheld media contract audit

Audited at accepted baseline d7dd700. GAMES volume root maps to /storage/roms per [storage seed](../../tools/release-image/system/kiddos-storage-seed.py) and [boot entry](../../firmware/boot/kiddos-early-start.sh). Hidden paths are ignored. Canonical containment and regular-file checks occur during discovery. Valid extensions and matching artwork are scanner eligibility checks. Validate actual image decoding independently.

| Folder | Accepted extensions | Core / artwork |
| --- | --- | --- |
| gb, gbc | gb or gbc respectively, zip | Gambatte |
| gba | gba, zip | mGBA |
| nes | nes, zip | FCEUmm |
| snes | sfc, smc, zip | Snes9x |
| genesis, megadrive | gen, md, bin, smd, zip | Genesis Plus GX |
| ngp, ngpc | ngp or ngc respectively, zip | Beetle NeoPop |
| arcade | zip, 7z | FBNeo |
| movies | mp4, mkv, avi, mov, m4v | Adjacent same-stem PNG then JPG |
| music | mp3, m4a, aac, flac, ogg, opus, wav, wma | Immediate playlist folder with cover.jpg then cover.png |
| tvshows | mp4, mkv, avi, mov, m4v, webm | Show-level poster.jpg, poster.png, cover.jpg, cover.png in that order |

[GamePlatform.hpp](../../device/working-ui/services/GamePlatform.hpp) defines folders and core filenames. Game artwork is same-stem PNG, JPG or WebP, in that order. Games and movies are immediate files, and display titles come from the stem. [LibraryData.cpp](../../device/working-ui/services/LibraryData.cpp) defines discovery, artwork, ordering and configuration reconciliation. Arcade needs an exact-version FBNeo DAT, short set names and verified member hashes including dependent parent sets and BIOS. Keep short names intact. A DAT match is a preflight check; actual launch is a separate gate. Unknown archives should be inspected with bounded read-only member enumeration and surfaced for review.

Music tracks can be nested and sort case-insensitively by full path. No playlist manifest is consumed. Prefer ordinal prefixes on exported filenames, with sufficient fixed width per playlist, and same-stem display text or validated embedded tags. The scanner initializes track titles from stems and [MusicMetadataReader.cpp](../../device/working-ui/services/MusicMetadataReader.cpp) provides tag reading. An ordinal change may invalidate a track's path-based resume checkpoint. Preserve stable playlist directories and unchanged track paths where possible. Surface reorder-induced path changes in sync preview. Alternate stable-path ordering would require a separately authorized runtime contract. [MusicArtworkResolver.cpp](../../device/working-ui/services/MusicArtworkResolver.cpp) resolves full filename + .cover.jpg/.cover.png, then MP3 APIC or FLAC PICTURE, then playlist cover. Never edit source tags.

Export TV as tvshows/Show/Season 01/Show - S01E01 - Title.ext. Episodes sort lexically by full path. The scanner accepts numbered season directories and has a legacy fallback when no valid seasons are found. Export only canonical seasons. Shared show artwork is an install dependency referenced by every installed season. [TVShowLauncher.cpp](../../device/working-ui/services/TVShowLauncher.cpp) runs playback and manages episode progression.

## Refresh, saves and controls

At app startup all four catalogs load and the active experience file reconciles relative paths, retains surviving collection order and appends new valid items in deterministic title/path order. Direct Play keeps its assignment and reports unavailable for a missing item. [Application.cpp](../../device/working-ui/app/Application.cpp), [ParentCenter.cpp](../../device/working-ui/app/ParentCenter.cpp), and [CatalogRefreshController.cpp](../../device/working-ui/app/CatalogRefreshController.cpp) distinguish startup load, Parent Center discovery and live reload. The latter polls slots/experience metadata, so content-only changes have no live refresh guarantee. Verify a normal startup after card reinsertion during acceptance and never touch configuration to force refresh.

Preserve /storage/.config/kiddos including music-state, movie-watch-later, tv-watch-later, game-progress, slots.conf and experience.conf. Music checkpoint stores absolute track path and position keyed by playlist path. RetroArch uses /storage/.config/retroarch/retroarch.cfg and effective launch options. [GameLauncher.cpp](../../device/working-ui/services/GameLauncher.cpp) logs save and savestate directories and [GameProgressStore.cpp](../../device/working-ui/services/GameProgressStore.cpp) resolves automatic resume state from effective configuration. Actual native save destination is device configuration evidence, so protect every unowned file regardless of folder or suffix. Reserve existing hidden runtime paths and never traverse or clean them.

[MovieLauncher.cpp](../../device/working-ui/services/MovieLauncher.cpp) and TV launcher use MPV SDL fullscreen and IPC with pause overlays. TV passes a 1:1 video-aspect override; movie does not. [mpv-input.conf](../../device/working-ui/mpv-input.conf) explicitly maps A/pause, B/ignore and directional seek. Both launchers disable MPV gamepad input and handle evdev independently. The existing evdev path handles pause and seek, exit chords, and TV shoulders. X/Y is absent from the committed media mapping. Confirm actual evdev codes before extending that mapping. Proposal: apply session-wide Stretch on start, Original using source DAR within the square viewport, and centered Crop using MPV scaling/panscan where the installed SDL VO supports it. Use IPC status feedback with transient OSD, independently test pause overlay interactions, and reset session state on launch. If deployed SDL VO cannot implement all three reliably, stop at the separate architecture gate rather than change playback backend implicitly. [MPV manual](https://mpv.io/manual/stable/)

The old remote-management milestone is useful as historical context only. The current native catalog and host tests are reusable acceptance oracles for exported layouts. There is no production Windows Media Manager in this branch.
