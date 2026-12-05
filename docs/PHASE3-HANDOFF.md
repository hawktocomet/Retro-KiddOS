# KiddOS Phase 3 correction handoff

**Updated:** December 5, 2026
**Status:** Corrections 3R-A through 3R-E and the Round 2 visual, control, and
resume-reset corrections are implemented and deployed to Blue. The owner has
confirmed the previous functional checks listed below; physical acceptance of
the Round 2 changes remains open.

## Baseline and current revision

- Worktree: `KiddOS-release-christmas-2026`
- Branch: `release/christmas-2026`
- Accepted Phase 2 baseline: `f867e131041bcff2cec4569f213125fd5609781a`
- Phase 3 implementation: `624e2c17588b680b728e55d84a5cc188f827d747`
- Phase 3 correction commits: `eaafc639dc5d23037054ef988450c263dff5fb34`
  (3R-A) and `257eece` (music experience, game progress and assistance
  corrections)
- Round 2 implementation commit: `8886bca1971b3515b793768070290a2ef2491102`
  (`Refine Phase 3 media experience and resume reset`).
- Round 2 handoff update: this document records the deployment and acceptance
  status for that commit.
- No merge, push, tag, release publication, or full firmware image build.
- Blue was the only device inspected and deployed. Purple and Green remain
  untouched. No ROMs were downloaded and multiplayer was not reintroduced.

## Correction package status

| Package | Implementation and evidence | Remaining acceptance |
|---|---|---|
| **3R-A — Choose & Play visuals** | Collection pages reuse Home's 2×2 artwork grid, tile dimensions, rounded image treatment, selection enlargement, background, header and category icon assets. Tile captions are removed and category icons use compact upper-right badges. The header keeps Home's visual hierarchy while replacing crowded page text with a small page marker. Page changes use a 130 ms directional slide. Collection selection state remains in the media browser across playback and Home. | Owner should review the corrected visual treatment and verify selection retention after returning Home on Blue. |
| **3R-B — music presentation/art** | Now Playing uses a 386×386 rounded track-art image inside a prominent Blue outline, fitted title text, artist/album metadata, compact track count and progress/time, icon-based transport state, clearly colored shuffle/repeat states, and one concise hint line. Track Selection is a separate 2×2 artwork grid; it highlights the playing track and playback continues while browsing. Explicit artwork sidecars take priority, then supported embedded MP3 APIC/FLAC PICTURE art, then playlist cover. Embedded images are cached by source path/size/mtime. Existing playlists without individual art remain playable. | Physical spacing/readability, art priority, and track-grid appearance remain owner checks. No track-by-track artwork fixture is confirmed on Blue. |
| **3R-C — music controls/pocket mode** | A toggles play/pause; B stops and returns Home; X toggles shuffle; Y toggles repeat; START opens Track Selection after a 180 ms Start+Select chord grace period; all D-pad directions are inactive on Now Playing; L/R change tracks on both music screens. The legacy double Start+Select exit chord cancels a pending track-selection shortcut and remains active. Track-grid A selects and B returns without changing the playing track. Shuffle defaults off and repeat-all on; each playlist stores its options and resume bookmark separately. Repeat off returns Home at playlist end. Manual music seeking is removed; movie/TV seek paths are unchanged. Home hold stops music. | **Pocket mode is deferred.** Previous bounded evidence remains current: short power presses suspend through systemd-logind, and no reliable display-only power path was demonstrated. This correction round did not repeat or extend that investigation. Existing automatic dimming remains. |
| **3R-D — cheats and progress protection** | The Round 1 cheat config-precedence fix remains in place and its visible gameplay effect was physically confirmed on Blue; the owner also confirmed Easy Mode off suppresses selected cheats. Resume and Fresh Start passed. Reset Resume Point now targets RetroArch's exact `<id>.state.auto` automatic state (not `<id>.auto`), preserves the base `.state` and native saves, propagates filesystem failures, and shows success/failure feedback. | Owner should verify Reset Resume Point with a disposable game and confirm the next Resume starts normally, then creates a new checkpoint on clean exit. Do not reset valued progress. Per-core save-state behavior remains unverified on additional systems. |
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

## Round 2 Reset Resume Point diagnosis

Blue runs RetroArch 1.20.0. KiddOS launches it with `--savestate` followed by
the managed base path `<config>/states/<id>.state`; RetroArch's v1.20.0
argument handling sets that as the state path and marks it as an explicit
override, so the global `savestate_directory` does not replace it. RetroArch's
automatic save and load functions append the literal `.auto` to that complete
path. The automatic resume file is therefore
`<config>/states/<id>.state.auto`.

The previous KiddOS helper used `replace_extension(".auto")`, producing
`<config>/states/<id>.auto`. `prepare()` consequently did not validate the
actual auto state, and Reset Resume Point removed the wrong path while
returning success because that wrong file was absent. RetroArch continued to
load the untouched `<id>.state.auto` at the next Resume launch. Successful-exit
metadata also referenced the wrong path, so the old validation record could
not be written. The corrected helper appends `.auto`; reset reports filesystem
errors, Parent Center provides visible result feedback, and the isolated test
creates the exact path generated by RetroArch and checks that base `.state`,
another game's state, metadata isolation, and native save data are preserved.

Evidence: Blue reports RetroArch 1.20.0; its help identifies `--savestate` as
the state-path override and the device contains an existing `.state.auto`
state file. The pinned upstream 1.20.0 sources show `-S` setting the explicit
state path, config loading skipping `savestate_directory` when that override
is set, and automatic load/save appending `.auto`:
[CLI parsing](https://github.com/libretro/RetroArch/blob/v1.20.0/retroarch.c#L6931),
[config precedence](https://github.com/libretro/RetroArch/blob/v1.20.0/configuration.c#L4165),
[automatic save path](https://github.com/libretro/RetroArch/blob/v1.20.0/command.c#L1260), and
[RetroArch v1.20.0 CLI documentation](https://github.com/libretro/RetroArch/blob/v1.20.0/docs/retroarch.6#L753).
No owner's game was launched or reset for diagnosis.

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
- Round 2 focused regressions passed: game-progress store (runtime `.state.auto`
  path, reset isolation and failure), navigation/START chord gate, artwork
  layout/130 ms transition, collection navigation and retained selection,
  Parent Center, music playback labels/state, and double-chord policy.
- Round 2 host and ARM64 builds passed. ARM64 output SHA-256:
  `aca03d60056237ac44bcc7051ece8ee27615499c7ce4979c6a180befb3bed6fb`.
- Hardware-service brightness, volume, timeout, and brightness-store tests:
  passed. Shell syntax and `git diff --check`: passed.
- Progress protection tests use isolated temporary data; no Blue game state or
  native save was reset or modified for testing.
- No playback was started and no audio setting was increased during this work.

## Blue deployment and health

Round 2 pre-deploy UI checksum:
`18a1028d42bb3bae755476136de35c5ef0d45ad4d3c8f1430502538a65d7c9e1`.
The incremental deployment transferred the UI and one changed managed
Gambatte remap (612,717 bytes in 26 chunks plus one small file), skipped 26
unchanged managed files, verified staging and installed checksums, and retained
rollback copies:

- UI rollback:
  `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-182557-79100`
- Gambatte remap rollback:
  `/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-deploy-20261205-182557-79100`

Final Blue checksums after deployment:

- UI: `aca03d60056237ac44bcc7051ece8ee27615499c7ce4979c6a180befb3bed6fb`
- Gambatte remap:
  `2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`

The deployed remap checksum initially matched the repository's managed file,
but the pre-deploy Blue remap contained additional P2–P8 mappings. To preserve
that pre-existing device-specific state, the exact retained pre-deploy remap
backup was restored after checksum comparison. Its final hash above matches
the original pre-deploy hash; the repository remap was not left on Blue.

Final passive check: KiddOS UI, hardware service, ConnMan, and SSHD were active
with zero restarts. No RetroArch or MPV process was running. `/storage` (ext4)
and `/storage/roms` (exFAT) were read-write and writable, with 4.0 GiB free on
`/storage`. No errors were recorded by `journalctl -p err` in the preceding
30 minutes. SSH remained available. No playback was started. No screenshot or
physical visual check was used as automated evidence; physical acceptance of
the Round 2 changes remains pending.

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

1. On Choose & Play, review the artwork-only tiles, upper-right category icons,
   Home header hierarchy, 130 ms page slide, incomplete-page behavior, and the
   remembered selection after playback returns Home. Existing page navigation
   has already passed physically.
2. Review Now Playing and Track Selection at 720×720. Verify the artwork
   outline, title/metadata spacing, state icons, START shortcut, inactive D-pad
   in Now Playing, A/B, shoulders, shuffle/repeat states, and the legacy
   Start+Select exit chord. Previously tested shuffle/repeat, track browsing,
   shoulder changes, Home stop, and playback resume remain passed. Manual music
   seeking is intentionally absent.
3. With a disposable exact-matched game that has no valued progress, create a
   resume point, Reset Resume Point, then verify the next Resume starts a new
   game and a later normal exit creates a new checkpoint. Confirm a following
   Resume uses that new point and native saves remain intact. Do not reset a
   valued resume point.
4. Previously accepted on Blue: enabled cheat effect, Easy Mode off preserving
   selections while suppressing cheats, Resume/Fresh Start, and the existing
   media/game input behaviors. Do not repeat these checks unless the owner
   detects a regression.
5. Pocket mode remains deferred; a short power press may still suspend and
   stop music. Existing automatic dimming remains.
6. After test ROMs arrive, check the remaining platform launch/scale/control
   paths. After another TV season arrives, verify its independent assignment,
   artwork, resume, episode order/advance, L/R controls, and season-end return.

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
