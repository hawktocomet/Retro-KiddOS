# KiddOS Phase 3 correction handoff

**Updated:** December 5, 2026
**Status:** Corrections 3R-A through 3R-E are implemented to the extent noted
below and deployed to Blue. Physical acceptance of the corrected experience
remains open.

## Baseline and current revision

- Worktree: `KiddOS-release-christmas-2026`
- Branch: `release/christmas-2026`
- Accepted Phase 2 baseline: `f867e131041bcff2cec4569f213125fd5609781a`
- Phase 3 implementation: `624e2c17588b680b728e55d84a5cc188f827d747`
- Phase 3 correction commits: `eaafc639dc5d23037054ef988450c263dff5fb34`
  (3R-A) and `257eece` (music experience, game progress and assistance
  corrections)
- No merge, push, tag, release publication, or full firmware image build.
- Blue was the only device inspected and deployed. Purple and Green remain
  untouched. No ROMs were downloaded and multiplayer was not reintroduced.

## Correction package status

| Package | Implementation and evidence | Remaining acceptance |
|---|---|---|
| **3R-A — Choose & Play visuals** | Collection pages use the same 2×2 artwork grid component and tile sizing, spacing, rounded treatment, selected-tile enlargement, background, header and selection colors as Home. Category and page information share a compact header. The old list/card renderer is gone. Edge paging, short final pages, and selection persistence reuse the accepted collection/navigation model. | Owner should check the deployed appearance and return-from-playback selection on Blue. |
| **3R-B — music presentation/art** | Now Playing is artwork-first with a 380×380 track-art area, readable title and metadata, compact progress/time, play state, track/playlist count, visibly enabled/off shuffle/repeat, and concise controls. Track Selection is a separate 2×2 artwork grid; it highlights the playing track and playback continues while browsing. Explicit artwork sidecars take priority, then supported embedded MP3 APIC/FLAC PICTURE art, then playlist cover. Embedded images are cached by source path/size/mtime. Existing playlists without individual art remain playable. | Physical readability, art priority, and track-grid selection remain owner checks. No track-by-track artwork fixture is currently confirmed on Blue. |
| **3R-C — music controls/pocket mode** | A toggles play/pause; B stops and returns Home; X toggles shuffle; Y toggles repeat; Up opens Track Selection; Down/Left/Right do not affect playback; L/R change tracks on both music screens. Track-grid A selects and B returns without changing the playing track. Shuffle defaults off and repeat-all on; each playlist stores its options and resume bookmark separately. Repeat off returns Home at playlist end. Manual music seeking was removed; movie/TV seek paths are unchanged. Home hold stops music. | **Pocket mode is deferred.** Blue routes short power presses through systemd-logind with `HandlePowerKey=suspend` and the `rk8xx_pwrkey` at `/dev/input/event0`; the UI does not monitor it and the hardware service opens only the GO-Super gamepad event stream. The DSI backlight reports brightness 10/99 and `bl_power=0`, while DRM connector `card0-DSI-1/dpms` reports `On`; writing either display control during MPV playback was not tested. `systemd-inhibit` is installed, but no inhibitor was active. A reliable music-only inhibitor, short/long press policy, ignored ordinary inputs, shoulder/volume operation while off, and brightness restoration are not implemented or validated. No kernel/driver/system changes or playback experiments were made, and no power savings are claimed. Existing automatic dimming remains. |
| **3R-D — cheats and progress protection** | Fixed the confirmed duplicate RetroArch config-key precedence defect (details below). Easy Mode remains Off by default; disabling it preserves choices while writing all generated cheat-enable flags Off. Recommended/All/Enabled filters and exact ROM matching remain. Resume loads a validated automatic resume state; Fresh Start disables auto-load/save; confirmed Reset Resume Point deletes only that game's `.auto` state and validation metadata. Native SRAM, battery, memory-card and other native saves are untouched. Parent game-library footer now advertises individual game settings; category library rows use the freed vertical space. | Re-test visible cheat effect on a correctly matched GB/GBC ROM and confirm child menu isolation. Gameplay was not started after deployment. Per-core save-state behavior remains unverified on new systems. |
| **3R-E — installed systems/content** | Blue has readable AArch64 core files for all seven supported groups: Gambatte, mGBA, FCEUmm, Snes9x, Genesis Plus GX, Beetle NeoPop, and FinalBurn Neo. Runtime launch resolves the core by platform, uses the `GO-Super Gamepad` RetroPad mapping, and falls back to the GB Kid Mode safety profile where a platform-specific profile is absent. Directory names determine ambiguous ZIP/BIN platform identity. ROMs require same-stem recognizable artwork. | Core presence and launch configuration are verified; gameplay, speed, square stretch, per-core saves, controls, and FBNeo set/BIOS compatibility are not. Blue has no representative files for GBA, NES, SNES, Genesis/Mega Drive, or Neo Geo Pocket/Color. Only Season 01 of the existing TV show is present. See content request below. |

## Game-assistance diagnosis

The owner had selected a cheat for an exact-matched installed GB ROM and Easy
Mode was enabled. Blue's generated per-game `.cht` had an enabled flag, so the
parent UI and data file looked correct, but gameplay showed no effect. The
launch path appended KiddOS's active `cheat_database_path` and
`apply_cheats_after_load=true` after copying a base profile that already
contained the disabled path and `apply_cheats_after_load=false` in the **same
config file**. RetroArch 1.20.0's config parser keeps the first occurrence of a
key in one file, so those first disabled values won. The launcher now removes
all KiddOS-managed keys from the copied profile and writes one authoritative
value for each. Focused host tests verify active/inactive cheat paths, apply
flags, and automatic-state flags. This demonstrates the corrected launch
configuration, not a visible in-game effect; the owner must retest on Blue.
Cheat support is still only claimed for exact-matched Gambatte ROMs.

Official RetroArch v1.20.0 parser source:
[config_file.c](https://github.com/libretro/RetroArch/blob/v1.20.0/libretro-common/file/config_file.c).
The installed Gambatte documentation lists RetroArch Cheats as supported:
[Libretro Gambatte core](https://docs.libretro.com/library/gambatte/).

## Artwork association for tracks

For a future desktop Media Manager, associate artwork using an adjacent file
whose name appends `.cover.jpg` or `.cover.png` to the **full** track filename.
For example, `Track 01.mp3.cover.jpg`. KiddOS resolves explicit sidecar first,
embedded MP3 ID3v2 APIC or FLAC PICTURE art second, and the playlist cover last.
Only local files are used; there is no online artwork retrieval. The hand-held
implementation accepts JPEG/PNG and caches extracted embedded art beneath
`/storage/.config/kiddos/music-artwork/`.

## Verification

- Focused frontend suite: **20 scripts passed**, covering architecture/input,
  catalog refresh, artwork/grid and collection navigation, game assistance,
  launch-profile generation, progress store, library data/migrations, media
  controls/workflow, music artwork/browser/playback/workflow, navigation,
  Parent Center, and PIN flows.
- Host application CMake build: passed at `/tmp/kiddos-phase3-host-build`.
- ARM64 application build: passed with GCC 16.2.0; output is AArch64 and links
  the expected SDL2 image/text/render libraries.
- Hardware-service brightness, volume, timeout, and brightness-store tests:
  passed. Shell syntax and `git diff --check`: passed.
- Progress protection tests use isolated temporary data; no Blue game state or
  native save was reset or modified for testing.
- No playback was started and no audio setting was increased during this work.

## Blue deployment and health

Pre-deploy UI checksum was
`08b31e752dfaba23734a4f29543fa0719dc0a4aca08524eb98054905eb5946e0`.
Incremental deployment changed two managed files (UI and Gambatte remap),
transferred 612,365 bytes in 26 chunks plus one small file, and skipped 26
unchanged managed files. The deployment script verified staging and installed
checksums and retained rollback copies:

- UI rollback:
  `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-172200-76317`
- Gambatte remap rollback:
  `/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-deploy-20261205-172200-76317`

Installed checksums:

- UI: `18a1028d42bb3bae755476136de35c5ef0d45ad4d3c8f1430502538a65d7c9e1`
- Gambatte remap: `fe43c95d8289adb05fe673534c4944ed7ea2439ef9fe6ab3457cbcde01c6f750`

After deployment, KiddOS UI, hardware service, ConnMan, and SSHD were active;
UI restart count was zero. No MPV or RetroArch process was running. `/storage`
and `/storage/roms` were writable; `/storage/roms` was exFAT read-write with
20.0 GiB free. The recent kernel-log scan showed no matching storage I/O,
exFAT, or MMC errors. The existing wireless-health timer remained scheduled;
no wireless diagnosis or change was performed. The display was at brightness
10 with `bl_power=0` before deployment. No screenshot/physical visual check was
used as automated evidence, and physical acceptance remains pending.

## Blue test-content request

No copyrighted ROMs or BIOS files should be downloaded. Please provide
owner-supplied legally usable test files, preferably homebrew or otherwise
authorized. Put each ROM directly under the named folder and give it adjacent
recognizable artwork with the same filename stem (`.png` preferred, also
`.jpg` or `.webp`). Keep the platform folder because ZIP and BIN extensions
are ambiguous.

| Missing platform sample | Folder and accepted game extensions |
|---|---|
| Game Boy Advance | `/storage/roms/gba/` — `.gba`, `.zip` |
| NES | `/storage/roms/nes/` — `.nes`, `.zip` |
| SNES | `/storage/roms/snes/` — `.sfc`, `.smc`, `.zip` |
| Genesis / Mega Drive | `/storage/roms/genesis/` or `/storage/roms/megadrive/` — `.gen`, `.md`, `.bin`, `.smd`, `.zip` |
| Neo Geo Pocket | `/storage/roms/ngp/` — `.ngp`, `.zip` |
| Neo Geo Pocket Color | `/storage/roms/ngpc/` — `.ngc`, `.zip` |
| FBNeo arcade (if the present set does not pass launch) | `/storage/roms/arcade/` — exact matching `.zip`/`.7z` set/revision, with its matching parent/support ROMs and any BIOS ROM sets required by that game |

No BIOS is needed for ordinary GB/GBC/GBA, NES, SNES, Genesis/Mega Drive, or
Neo Geo Pocket/Color cartridge test content. Optional/feature-specific files:
Gambatte `gb_bios.bin`/`gbc_bios.bin` for the official bootloader; mGBA
`gba_bios.bin` only when “Use BIOS file if found” is enabled; FCEUmm
`disksys.rom` for Famicom Disk System (not included in the current catalog's
accepted extensions); Snes9x `BS-X.bin`/`STBIOS.bin` for Satellaview/Sufami
Turbo; Genesis Plus GX `bios_MD.bin` for the optional startup boot ROM. The
Neo Geo Pocket core page does not list an external firmware file. Sega CD is
outside this release's supported platform scope. FBNeo BIOS requirements
depend on the exact set; matching support ROMs belong beneath the RetroArch
system directory's `fbneo/` folder. Blue's configured system directory is
`/storage/.config/retroarch/system`. Check the
[Gambatte BIOS guidance](https://docs.libretro.com/library/gambatte/),
[mGBA BIOS guidance](https://docs.libretro.com/library/mgba/),
[FCEUmm BIOS guidance](https://docs.libretro.com/library/fceumm/),
[Snes9x BIOS guidance](https://docs.libretro.com/library/snes9x/),
[Genesis Plus GX BIOS guidance](https://docs.libretro.com/library/genesis_plus_gx/),
[Beetle NeoPop core documentation](https://docs.libretro.com/library/beetle_neopop/), and
[FBNeo set/BIOS guidance](https://docs.libretro.com/library/fbneo/) for those
content-specific cases. BIOS files are owner-supplied; do not download them.

For TV season acceptance, add at least two ordered episodes for another season
under the existing show, for example:
`/storage/roms/tvshows/<show>/Season 02/`, named with season/episode numbers
such as `S02E01` and `S02E02`. The show-root poster is shared across seasons;
provide `poster.jpg`/`.png` or `cover.jpg`/`.png` if the new show has different
art. A sidecar track-art sample such as `song.mp3.cover.jpg` (or supported
embedded MP3/FLAC art) would also allow visual acceptance of individual music
artwork; playlist cover fallback already works.

For non-destructive game-progress/cheat acceptance, use an exact-matched
GB/GBC test game with no valued in-game progress or a dedicated test copy.
Do not reset or use a valued automatic resume point or native save. Confirm
cheat effects during a controlled owner session; no unattended playback is
needed.

Prefer direct SD-card ingestion for substantial content rather than copying
large media collections over Wi-Fi. No SD-card operation was performed here.

## Consolidated owner acceptance checklist

On Blue, freely evaluate and return one consolidated set of feedback:

1. Check that Choose & Play uses the Home grid styling in Games, Movies, Music,
   and TV; test page edges, incomplete pages, and selected-item retention after
   playback.
2. Review Now Playing and Track Selection at 720×720; test A/B/X/Y, D-pad
   behavior, shoulders, shuffle/repeat persistence, playback resume, and Home
   stop. Check per-track art with a provided sidecar/embedded sample. Manual
   music seeking is intentionally absent.
3. Pocket mode is **not implemented**. A short power press still uses system
   suspend and can stop music; do not treat it as display-only mode. Existing
   automatic dimming remains.
4. With a disposable exact-matched GB/GBC game, confirm Easy Mode and an
   individual selected cheat now change gameplay; disable Easy Mode and verify
   choices remain selected. Verify RetroArch configuration/cheat menus remain
   unavailable to children.
5. With a test game that has no valued progress, check Resume, Fresh Start,
   explicit Reset Resume Point, and native-save retention. Avoid resetting any
   game with valued progress.
6. Check the added platform/core mappings, full-screen 720×720 stretch,
   controller and hardware controls, native saves, and Resume/Fresh Start on
   Blue after representative ROMs are supplied.
7. When a second TV season is supplied, verify independent assignment, artwork,
   season-local resume, episode order/advance, existing L/R controls, and return
   Home at that season's end without crossing into another season.

Do not mark Phase 3 physically accepted until the owner has reviewed the
corrected build. Automated tests and device health checks are not physical
acceptance.

## Future roadmap and remaining release gates

The approved Phase 4 Parent Center, game visual styles, and centralized theme
requirements, plus Phase 5 Media Manager and provisioning requirements, are
recorded in [Product and Technical Roadmap](PRODUCT-AND-TECHNICAL-ROADMAP.md).
The Phase 4 redesign and theme selector were not implemented in this correction
assignment.

The broader Christmas release gates remain open:

- Full-length movie endurance.
- Unaltered full-episode TV endurance.
- Final firmware image build and physical boot.
- First-boot provisioning and unique device identities.
- Wireless fallback and reboot validation.
- Cold-boot audio persistence.
- Three-device provisioning and acceptance.
- Final storage-integrity and release regression checks.

The two failed Phase 2 TV acceptance supervisor units visible on Blue remain
recorded unrelated issues; they were not restarted or investigated.
