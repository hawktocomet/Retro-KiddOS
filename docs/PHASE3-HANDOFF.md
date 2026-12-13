# KiddOS Phase 3 acceptance and handoff

**Updated:** December 11, 2026
**Status:** The owner has physically accepted Choose & Play, Reset Resume Point
(including clearing an existing checkpoint and creating/restoring a new one),
and music functionality on Blue. Previous/next icon refinement was deferred at
Phase 3 and is now implemented in Phase 4.5A. The later Music Pocket Mode
Select-hold correction is physically accepted on Blue at generation
`20261210-222526-150403`. Additional console compatibility, independent
TV-season acceptance, legacy checkpoint migration behavior, and final release
integration/endurance work remain open.

**Current release-direction note — December 11, 2026:** This handoff retains
historical Phase 3 detail. Its older three-device/final-image gate is
superseded by the two-device Blue/Purple goal and current physical gate in
[`CURRENT-PRODUCT-DIRECTION-2026-11-30.md`](CURRENT-PRODUCT-DIRECTION-2026-11-30.md)
and [`overnight/2026-12-11-christmas-release-acceptance.md`](overnight/2026-12-11-christmas-release-acceptance.md).
Green becomes the post-Christmas development device; Media Manager and
independent factory-image work are deferred.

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
- Round 3 correction commit: `c7aadcb` (`Align Phase 3 collection visuals and
  trace resume lifecycle`).
- Round 3 reset-path correction: `5104ad9` (`Fix RetroArch resume checkpoint
  targeting`).
- Round 3 music spacing correction: `3b45196` (`Space Now Playing transport
  icons evenly`).
- Git baseline for the Phase 4 handoff: `7090c5326c6d448cb45f28298f8f863ee93870ce`
  (`Document verified Phase 3 reset correction`), before this documentation
  closeout commit.
- No merge, push, tag, release publication, or full firmware image build.
- Blue was the only device inspected and deployed. Purple and Green remain
  untouched. No ROMs were downloaded and multiplayer was not reintroduced.

## Correction package status

| Package | Implementation and evidence | Remaining acceptance |
|---|---|---|
| **3R-A — Choose & Play visuals** | The owner confirmed Choose & Play looks good. No changes were made to it during this correction. | Accepted; do not revise further absent a new owner finding. |
| **3R-B — music presentation/art** | Now Playing retains the approved artwork, START shortcut, shuffle/repeat, and navigation. The original five transport glyphs shared a horizontal centerline, with play/pause centered at x=360. Phase 4.5A adds distinct previous/next and shuffle/repeat/grid symbols, physical button badges, and reserved text regions without changing the child music mappings. | Phase 4.5A controls and spacing await physical review; the owner previously accepted the restart/resume, playlist, volume, mute, and Home rocker behavior. |
| **3R-C — music controls/pocket mode** | A toggles play/pause; X toggles shuffle; Y toggles repeat; START opens Track Selection after a 180 ms Start+Select chord grace period; all D-pad directions are inactive on Now Playing; L/R change tracks on both music screens. B in Now Playing is now inert; B in Track Selection returns without changing the track. The legacy double Start+Select exit chord cancels a pending track-selection shortcut and remains active. Shuffle defaults off and repeat-all on; each playlist stores its options and one session checkpoint. Repeat off returns Home at playlist end. Manual music seeking is removed; movie/TV seek paths are unchanged. Home hold stops music. Phase 4.5 clarified that only reopening a playlist resumes its checkpoint; intentional track changes start at zero. | Phase 4.5A corrections are built and await physical review. Music pocket mode remains deferred. Earlier investigation found short power presses suspend through systemd-logind and did not establish a reliable display-only power path. Existing automatic dimming remains. |
| **3R-D — cheats and progress protection** | Enabled cheat effects, Easy Mode off, Resume, Fresh Start, and Reset Resume Point are owner-confirmed passes. The reset correction targets RetroArch's effective automatic state and the former KiddOS hash-path checkpoint, preserves manual states and native saves, and reports Removed, Already Clear, or Failed distinctly. The owner accepted reset, normal Resume after clearing, and creation/restoration of a new checkpoint. | Legacy checkpoints without KiddOS metadata remain loadable but are not overwritten automatically. Their migration/management behavior remains an open compatibility item. Additional console compatibility, including per-core save-state behavior, remains unverified. |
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
flags, and automatic-state flags. The owner later confirmed enabled cheat
effects and that Easy Mode Off suppresses them while retaining selections on
Blue. Cheat support is still only claimed for exact-matched Gambatte ROMs.

Official RetroArch v1.20.0 parser source:
[config_file.c](https://github.com/libretro/RetroArch/blob/v1.20.0/libretro-common/file/config_file.c).
The installed Gambatte documentation lists RetroArch Cheats as supported:
[Libretro Gambatte core](https://docs.libretro.com/library/gambatte/).

## Reset Resume Point runtime investigation

The owner completed one diagnostic reproduction on Blue. Journal evidence from
that run establishes the root cause; no source-only path inference is used as
the diagnosis.

- Installed UI at reproduction: SHA-256
  `2d1a1ddbab16f8463663976e041242d9a29b8ea1152a8c56eb594581407d063d`.
- Parent Center and the launcher both selected `Kirby's Dream Land` at
  `/storage/roms/gb/Kirby's Dream Land.gb`, identity `8d97699ab238e8f1`, core
  `/storage/cores/gambatte_libretro.so`, with mode `Resume`.
- Effective base configuration logged by KiddOS had
  `savestate_directory="~/roms/savestates/arcade"`,
  `sort_savestates_enable="true"`, and process `HOME=/storage`. The temporary
  launch profile enabled automatic load/save and did not override the state
  directory or sorting.
- KiddOS passed the deprecated `--savestate` argument naming
  `/storage/.config/kiddos/game-progress/states/8d97699ab238e8f1.state`.
  RetroArch's own runtime log then reported “Redirecting save state” to
  `/storage/roms/savestates/arcade/Gambatte/Kirby's Dream Land.state`.
  `/usr/lib/libretro/gambatte_libretro.info` identifies the sorted core folder
  as `Gambatte`.
- At 19:18:50 RetroArch found and successfully auto-loaded
  `/storage/roms/savestates/arcade/Gambatte/Kirby's Dream Land.state.auto`
  (26,888 bytes in that runtime log). It saved the automatic state at normal
  exit around 19:18:53. KiddOS instead inspected the absent hashed `.state.auto`
  and could not write its metadata.
- At 19:19:11 Reset Resume Point attempted removal only at the hashed KiddOS
  path. The log says `attempted=0 reason=absent`, metadata was absent, yet the
  operation returned `success`. The actual RetroArch checkpoint was not
  touched.
- At 19:19:16 the next Resume launch again found and successfully loaded the
  same RetroArch `.state.auto` path (26,888 bytes in the runtime log), then
  saved there on exit. A later read-only device listing still found that file
  at 8,215 bytes with a December 5 19:19 timestamp. It was not deleted by the
  owner reproduction, diagnostic collection, build, or deployment.

**Root cause:** RetroArch's effective sorted savestate configuration
redirected automatic state I/O to its configured directory, per-core folder,
and ROM stem. KiddOS reset and integrity metadata targeted a separate per-game
hash path. Because reset treated an absent target as success, the UI falsely
claimed it had reset a checkpoint while RetroArch continued loading the actual
one.

The correction resolves the configured directory, `HOME` expansion, sort
setting, and core `.info` corename before launch. Its append profile pins those
state settings for the session; the deprecated `--savestate` argument is no
longer passed. Resume metadata and Reset Resume Point target the same actual
`<ROM stem>.state.auto` that RetroArch uses. Reset also clears only the old
KiddOS automatic hash-path file and that game's metadata, while preserving
manual state files and native saves. The result distinguishes `Removed`,
`Already Clear`, and `Failed`; Parent Center no longer reports success when no
checkpoint was removed.

For an existing automatic checkpoint without KiddOS's integrity manifest,
Resume may load it, but automatic overwrite remains disabled to protect the
legacy file. After a confirmed reset, Resume starts without that checkpoint;
the next normal exit can create a new managed checkpoint and metadata. No
checkpoint was deleted during this investigation or correction. The diagnostic
marker was removed after the captured logs were collected.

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
- Round 3 focused regressions passed: game-progress store, artwork-grid badge
  geometry, collection paging/selection, Parent Center menu, and music playback
  controller behavior. Navigation and Start+Select chord regressions also
  passed during this correction round.
- Round 3 host build passed at `/tmp/kiddos-phase3-host-build`. ARM64 build
  passed; output SHA-256:
  `2d1a1ddbab16f8463663976e041242d9a29b8ea1152a8c56eb594581407d063d`.
- Runtime correction regressions passed: sorted and unsorted RetroArch state
  paths, `~/` expansion, the captured `Gambatte/<ROM stem>.state.auto` reset
  path, legacy load-only protection, distinct reset results, and preservation
  of manual states/native saves. Launch-profile, five-icon spacing, Parent
  Center, navigation/chord, music-playback, and artwork-grid regressions passed.
- Host CMake build passed. ARM64 build passed with GCC 16.2.0 and produced an
  AArch64 executable; output SHA-256:
  `d78923c76153a9c92574f3df17f62c1d85731c6cef6ece35c46cdda34aaa05d0`.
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

## Round 3 diagnostics-build deployment (before owner reproduction)

The pre-reproduction incremental deployment replaced the intermediate Round 3 UI
`97b457366a5f4beff8cc86e5cbfd5b9cd4843cb3b559ffe0550bf1faa2fadb90` with the
ARM64 output above. It transferred 613,541 bytes in 26 UI chunks plus one small
managed remap, skipped 26 unchanged files, and verified staged/installed
checksums. Rollbacks retained:

- Immediate UI rollback (intermediate Round 3 build):
  `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-190903-81295`
- Prior Round 2 UI rollback:
  `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-190331-80707`
- Gambatte remap rollback:
  `/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-deploy-20261205-190903-81295`

Blue checksums at that deployment:

- UI: `2d1a1ddbab16f8463663976e041242d9a29b8ea1152a8c56eb594581407d063d`
- Gambatte remap:
  `2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`

The Round 3 deployer briefly installed the repository Gambatte remap, so the
exact retained device-specific pre-deploy copy was restored and verified by
SHA-256. It preserves Blue's additional P2–P8 mappings; the repository remap
was not left on the device. The diagnostic marker was armed for the owner
reproduction, then the logs were collected and the marker removed before the
runtime correction deployment.

Passive check at that deployment: KiddOS UI, hardware service, ConnMan, and SSHD were active
with zero restarts. No RetroArch or MPV process was running. `/storage` (ext4)
and `/storage/roms` (exFAT) were read-write and writable, with 4.0 GiB free on
`/storage`. No priority errors were recorded after the final deployment. SSH
remained available. No playback or game was started by the engineer. Blue is
idle in the normal UI; no visual acceptance is claimed.

## Round 3 correction deployment and health

The incremental deployment to Blue changed two files: the ARM64 UI and the
repository Gambatte remap. It transferred 615,405 bytes in 26 UI chunks and one
remap transfer; 26 files were skipped by SHA-256 comparison. Staged and
installed checksums passed. The UI installed SHA-256 is
`d78923c76153a9c92574f3df17f62c1d85731c6cef6ece35c46cdda34aaa05d0`, matching
the ARM64 build. Immediate UI rollback is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-195152-83549`.

The device-specific Gambatte remap was backed up before deployment, restored
afterward, and verified as SHA-256
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`. Copies
remain at
`/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-round3-followup`
and
`/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-deploy-20261205-195152-83549`.
The second is the deployer's rollback copy of the repository remap.

The owner checkpoint at
`/storage/roms/savestates/arcade/Gambatte/Kirby's Dream Land.state.auto`
remained 8,215 bytes with SHA-256
`4f061f6c6d319344ad4b3b50a0c4963816d6cfcefc695021e743bf493fd9840e` before
and after deployment. It was not loaded, deleted, or modified during
deployment. The diagnostic marker is absent.

Post-deployment passive health: KiddOS UI, hardware service, ConnMan, and SSHD
were active; UI `NRestarts=0`; SSH remained available; RetroArch and MPV were
stopped. `/storage` remained writable with 4.0 GiB free. No recent storage
errors were found. Blue is at Home; no game or media playback was started and
the device was not rebooted. Rollback is available without touching game data.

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

## Physical acceptance recorded December 5, 2026

The owner reports that the deployed Blue build is accepted for these Phase 3
core behaviors:

- **Accepted installed UI:** SHA-256
  `d78923c76153a9c92574f3df17f62c1d85731c6cef6ece35c46cdda34aaa05d0`, matching
  the ARM64 build. Git implementation baseline for the next session:
  `7090c5326c6d448cb45f28298f8f863ee93870ce`.

- **Reset Resume Point:** clears the selected game's existing automatic
  checkpoint; Resume then starts normally; a later exit creates a new
  checkpoint that Resume restores.
- **Choose & Play:** accepted, including the previously reviewed visual and
  selection behavior.
- **Music:** functionality accepted. Previous/next icon aesthetics are
  explicitly deferred at the owner's discretion.

Previously accepted Blue behaviors remain accepted, including enabled cheat
effects, Easy Mode suppression while retaining selections, Resume/Fresh Start,
and existing media/game controls. Automated tests and passive device-health
checks remain supporting evidence and are not physical acceptance.

## Outstanding Phase 3 and release items

**Phase 4.5 update:** the previously deferred previous/next icon refinement is
implemented in the 4.5 music screen. The earlier Pocket Mode deferral was later
resolved; the current Select-hold behavior and hints passed all eight owner
checks on Blue at generation `20261210-222526-150403`. See
[`2026-12-11-music-pocket-select-hold-correction.md`](overnight/2026-12-11-music-pocket-select-hold-correction.md).

- **Additional console compatibility testing:** test representative
  owner-supplied content across the supported systems, including launch,
  performance, display scale, controls, and per-core save behavior. Required
  test-content notes remain in the Blue test-content request above.
- **Independent TV-season acceptance:** provide another season and verify its
  independent assignment, artwork, resume, episode order/advance, L/R
  controls, and season-end return.
- **Music Pocket Mode:** implemented and physically accepted on Blue for the
  current Pocket Mode Select-hold correction. All eight owner checks passed on
  generation `20261210-222526-150403`; final-image and three-device
  qualification remain open.
- **Music icon polish:** addressed by Phase 4.5; physical visual review is
  pending.
- **Legacy checkpoint migration behavior:** legacy automatic checkpoints
  without KiddOS metadata are loadable but remain protected from automatic
  overwrite; decide and validate the future migration/management behavior.
- **Final release integration and endurance testing:** complete full-length
  movie and unaltered full-episode TV endurance, final firmware integration
  and physical boot when separately authorized, first-boot provisioning and
  unique device identities, wireless recovery/reboot validation, cold-boot
  audio persistence, three-device acceptance, and final storage-integrity and
  release-regression checks.

## Future roadmap and remaining release gates

The approved Phase 4 Parent Center, game visual styles, and centralized theme
requirements are handed off in [PHASE4-HANDOFF.md](PHASE4-HANDOFF.md). Phase 4
implementation has not started in this correction assignment. Phase 5 Media
Manager and provisioning requirements remain in the [Product and Technical
Roadmap](PRODUCT-AND-TECHNICAL-ROADMAP.md).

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
