# KiddOS Christmas 2026 — Phase 4 implementation handoff

**Prepared:** December 5, 2026
**Worktree:** `KiddOS-release-christmas-2026`
**Branch:** `release/christmas-2026`
**Starting commit:** `8d59c1638efd84e492c8ba982714dc272ac09ff3`
**Implementation status:** implemented, host/ARM64 checked, and deployed on
Blue; owner physical acceptance is pending.

This handoff records the Phase 4 implementation and its evidence. Automated
tests and passive device checks do not establish handheld acceptance. Blue was
updated incrementally on December 5, 2026; the physical screen and parent
workflows still need the owner's consolidated review.

## Work packages

### Parent Center navigation

The compact settings view is now a vertical, grouped menu with Content, Device,
and Security & Information sections: Games, Movies, Music Playlists, TV Shows,
Wi-Fi, Sound & Display, Appearance, Change PIN, and Device Information. Rows
use the shared palette and selection treatment. A confirms and B backs out;
the existing PIN entry and Wi-Fi credential workflows remain in use.

### Content management

Each category independently stores Direct Play or Choose & Play. The parent
library exposes All, Approved, and Hidden filters; games also have platform
filtering. Rows show artwork, title, approval state, and game platform where
applicable. Bulk actions report the count and affect only the filtered rows;
the operation fails as a whole if hiding would hide a Direct Play assignment.
Choose & Play ordering defaults alphabetically. The order editor supports A
to pick/drop, Up/Down to move, and B to cancel an unfinished move. Newly
approved content is appended when a manually ordered collection already
exists. The four Home categories retain their fixed 2×2 positions and empty
categories are visibly disabled.

New configuration uses `KIDDOS_EXPERIENCE_V3`. Existing V1/V2 settings migrate
without discarding assignments or approved membership. Existing approved
order is retained as manual order; previously assigned Direct Play content is
included in the accepted content set. New catalog items are hidden until a
parent approves them. Switching playback modes preserves the Direct Play
assignment and collection membership independently. Details are in the
[SD-card data contract](SD-CARD-DATA-CONTRACT-v1.md).

### Individual game settings

Games exposes a visible `X GAME SETTINGS` action. Per-game settings retain
Resume/Fresh Start, confirmed Reset Resume Point, the Easy Mode master switch,
individual assistance selection, and a visual-style override. Easy Mode stays
off by default; turning it off retains selections and suppresses them on the
next launch. The accepted Phase 3 checkpoint resolver and reset implementation
remain in use.

No shader effect beyond Original is exposed. Every system default is Original;
the per-game choices are Use System Default and Original. Installed
RetroArch filters and performance were not tested during deployment.
LCD/CRT/soft-pixel candidates remain unavailable until capability and
performance checks on representative games.

### Sound, display, and Wi-Fi

Maximum volume reuses the persisted shared audio policy and hardware-service
reload path. Maximum brightness is persisted in
`brightness-limit.conf` and enforced by the hardware service on startup,
rocker input, and policy reload. Lower limits clamp current output; raising a
limit does not raise current output. Brightness defaults to 100% when no
setting exists. Audio percentages are logical control values, not sound
pressure measurements. Existing mute routing and audio guard behavior are
preserved.

Parent Wi-Fi controls show radio/connection state, saved and available
networks, signal where ConnMan reports it, IP address, and MAC address. The
existing credential flow remains; forgetting a saved network requires
confirmation. Turning Wi-Fi off preserves credentials. `wifi-enabled.conf`
stores the parent preference. A missing preference is deliberately a no-op,
so the release startup policy will not change development Blue unless it has a
preference. The release unit applies it after ConnMan and storage seeding;
the existing early-start script also applies it for devices using the stock
startup hook. Wireless recovery treats `wifi-enabled=0` as an intentional
offline state after driver/service health checks pass. Clean release
provisioning seeds Wi-Fi disabled. No router, kernel, or wireless-driver
changes were made.

### PIN, Device Information, and themes

The four-digit PIN remains a salted SHA-512 crypt hash. Parent Center locks
when it returns to Home and after five minutes without controller activity.
After five incorrect attempts it enforces a five-second retry delay. Changing
the PIN requires current-PIN verification and new-PIN confirmation.

Device Information reads hostname, build version, battery, `/storage`
capacity/free space, and counts from the actual game, movie, playlist, and TV
catalogs. Unavailable readings are labeled unavailable.

The shared palette supports Blue, Purple, Green, Pink, Red, Orange, Teal, and
Graphite across Home, media and music screens, Parent Center, PIN screens,
panels, selection accents, icons, and indicators. Artwork is unchanged. Blue
uses the existing accepted UI colors. Core palette values
(`background / panel / selection / accent / text`) are:

| Theme | RGB values |
|---|---|
| Blue | `12,18,42 / 28,38,68 / 42,58,88 / 80,190,255 / 245,248,255` |
| Purple | `22,16,40 / 43,32,70 / 75,55,112 / 190,145,255 / 245,248,255` |
| Green | `12,30,25 / 24,55,45 / 37,83,65 / 105,220,150 / 245,248,255` |
| Pink | `38,18,33 / 67,33,57 / 105,49,83 / 255,135,190 / 245,248,255` |
| Red | `37,17,23 / 67,30,38 / 105,42,52 / 255,120,130 / 245,248,255` |
| Orange | `37,25,13 / 67,46,24 / 105,70,32 / 255,175,85 / 245,248,255` |
| Teal | `10,31,34 / 21,56,61 / 32,86,91 / 82,220,210 / 245,248,255` |
| Graphite | `22,24,29 / 41,44,52 / 65,71,82 / 185,195,210 / 245,248,255` |

Each palette also defines muted, success, warning, error, and artwork-frame
colors centrally in `ui/ThemePalette.hpp`. Muted is `155,177,215` across the
themes; artwork-frame repeats the theme accent. Status values are:

| Theme | Success / warning / error RGB |
|---|---|
| Blue | `110,230,160 / 255,190,110 / 255,115,115` |
| Purple | `132,226,180 / 255,202,130 / 255,135,160` |
| Green | `125,238,170 / 246,211,125 / 255,130,125` |
| Pink | `135,230,170 / 255,207,130 / 255,132,145` |
| Red | `130,225,155 / 255,198,118 / 255,120,120` |
| Orange | `145,225,150 / 255,212,120 / 255,128,110` |
| Teal | `116,232,177 / 248,210,125 / 255,127,130` |
| Graphite | `130,220,170 / 238,200,130 / 245,130,135` |

A host contrast regression checks the palette text treatment.

## Configuration and Phase 5 contracts

- `experience.conf`: V3 stores, for each of Games, Movies, Music, and TV, a
  mode (`D` or `C`), ordered Choose & Play membership, approved/hidden state
  references, and order mode (`A` or `M`), followed by legacy music options.
  Paths are validated ROM-root-relative references. Older versions migrate in
  place; malformed files fail closed.
- `brightness-limit.conf`: `version=1` and `maximum=10` through `maximum=100`
  in ten-point steps. Missing means 100%. Hardware service applies this limit.
- `audio.conf`: existing shared audio settings contract, with
  `version=1`, `volume=<0..100>`, `maximum=<0..100>`, and
  `muted=<true|false>`. The existing clean-setting defaults remain maximum
  40%, current volume 25%, unmuted; existing device values are preserved.
  Parent controls adjust the maximum in five-point steps, and the limit is
  shared by speaker and headphone output.
- `wifi-enabled.conf`: one line, `wifi-enabled=0` or `wifi-enabled=1`.
  Missing means leave current radio state unchanged. Release provisioning
  writes `wifi-enabled=0`; saved credentials remain under ConnMan control.
- `theme.conf`: `version=1` and `theme=<Blue|Purple|Green|Pink|Red|Orange|Teal|Graphite>`.
  Missing means Blue.
- `game-visual-styles.conf`: header `KIDDOS_GAME_VISUAL_STYLES_V1`, one
  `system "<group>" "original"` row for each of `gb`, `gbc`, `gba`, `nes`,
  `snes`, `genesis`, `ngp`, `ngpc`, and `arcade`, and optional
  `game "<ROM-root-relative path>" "default|original"` rows. Unsupported
  effects are not accepted by the parser.
- PIN: `/storage/.config/kiddos/pin.hash` contains one OpenSSL SHA-512 crypt
  (`$6$`) hash line, salted, mode `0600`. The KiddOS configuration directory
  is mode `0700`. The file never contains a plaintext PIN. The first-use
  default is `1234`. For Phase 5 offline reset, with the SD card mounted on the
  desktop, remove only `/storage/.config/kiddos/pin.hash` (the corresponding
  path on the mounted Storage partition). Next initialization creates the
  default PIN. Preserve every other configuration file and directory. Do not
  clear KiddOS configuration, content, restrictions, identity, or progress.
  The desktop Media Manager is not part of Phase 4.
- Theme provisioning contract: write a valid `theme.conf` atomically before
  first boot; an absent file keeps Blue. Device name and unique identity
  provisioning remain Phase 5 work.

Settings are written by the application with temporary files and rename where
practical. Changes that could destroy or disconnect saved state ask for
confirmation; ordinary settings save on selection. Failed persistence is
reported and does not claim success.

## Verification evidence

- Host KiddOS UI CMake build: passed at `/tmp/kiddos-phase4-build`.
- Host hardware-service build and test suite: passed, including brightness
  limits, volume policy, and existing audio behavior.
- ARM64 KiddOS UI build: passed; SHA-256
  `f0d2234705df6103669d2ec7ae0e2690ee2fca9f4c3b04093794ee819515091e`.
- ARM64 hardware-service build: passed; SHA-256
  `c504e8cd87cf94cf9bffe39ac1f36e8db1d4ed621f3961a111378d51b6e3e73a`.
- All 27 `device/working-ui/tests/run-*.sh` suites passed, including content
  schema/migration, navigation, parent menu/content, PIN, Wi-Fi, and existing
  game, media, and music regressions.
- Incremental-deploy dry-run tests passed, including the device-remap
  preservation mode. All four release-image regression scripts passed,
  including intentional Wi-Fi-off startup/recovery handling. Final
  `git diff --check`, shell syntax checks, and image-builder shell parsing
  passed.
- Workstation and build workspace had about 54 GiB free before build work.
  No full firmware image was built.

ARM64 artifacts and rollback copies are local in the external
`Build-Workspace`:

- UI: `build/arm64/kiddos-ui`; previous artifact retained at
  `build/arm64/kiddos-ui.pre-build-20261205-214010`.
- Hardware service: `build/arm64/hardware-service/retropixel-server`; previous
  artifact retained at
  `build/arm64/hardware-service/retropixel-server.pre-phase4-20261205`.

The deployed UI and hardware checksums match these ARM64 builds.

Implementation commits on `release/christmas-2026`:

- `69d99d7` — implement Phase 4 Parent Center.
- `9a8ad34` — persist parent Wi-Fi policy across startup.
- `f1bba9e` — preserve device remap during incremental deployment.

## Blue deployment and physical acceptance

### Blue preflight and deployment

The deployment started from clean worktree commit
`a00633ae8914720116762c3513741a16fcee9631`. Preflight confirmed `/storage` had
4.0 GiB free, `/storage/roms` had 20.0 GiB free, and the writable `/tmp`
staging filesystem had about 460 MiB free. The UI, hardware service, ConnMan,
and SSH were active. ConnMan reported online; Wi-Fi was powered and connected.
`wifi-enabled.conf` was absent, so startup policy leaves Blue's radio state
unchanged. No game or media process was running.

The existing experience configuration was V2 (SHA-256
`5bd2a79771c8bbdce155e2f1b2b206aa9deb18afd2deaece9eed5a1f901f66a3`). A
verified copy was retained at
`/storage/.config/kiddos/experience.conf.pre-phase4-a00633a-20261205` before
the UI started. The UI migrated it to V3; `slots.conf` remained unchanged.
The PIN hash, audio settings, brightness setting, game progress metadata,
automatic checkpoint, and controller configuration were checksummed before
and after deployment. Audio remained at volume 30%, maximum 40%, unmuted;
brightness remained at 10%. No tighter brightness limit was present.
The migrated V3 experience checksum is
`e9540f9b2c6582df557ac97ff24ca5a577114012694c4a981fb6bc2657dd00b7`;
unchanged `slots.conf`, `audio.conf`, `brightness.conf`, and `pin.hash` have
SHA-256 values `e719231e127c447a9084baebee344b5a8ef107117afd81302b5fba59f044eea5`,
`b54257de0b627797217c735e8c38d3cef1f9f2592b493dda9e822c3e41dc3615`,
`387a1a2fb807f3b82c59dc8faf5495b317a06f3fd8e7b5624f01596c6feecdc6`, and
`bdc259b513d78b2f82b71ca70b50a2460479aa435e8624f49ca9a9f39e68387d`,
respectively.

The hardware service was transferred in 24 KiB chunks using the existing
deployment script's `send` command, verified before install, atomically
replaced, and restarted. Installed SHA-256 is
`c504e8cd87cf94cf9bffe39ac1f36e8db1d4ed621f3961a111378d51b6e3e73a`. Its
previous executable is retained at
`/storage/.config/kiddos/retropixel-server.pre-deploy-phase4-a00633a-20261205`
(previous SHA-256
`b68e3e7293c7dacda9dc562a0c73dc708453c137a5dfa52358738f292f8795e2`).

The UI incremental deployment used
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. It installed three changed files (UI,
Wi-Fi helper, and early-start script), transferred 803,891 bytes in 34 chunks,
and skipped 24 unchanged files. Installed UI SHA-256 is
`f0d2234705df6103669d2ec7ae0e2690ee2fca9f4c3b04093794ee819515091e`.
Installed Wi-Fi helper SHA-256 is
`445999df314313e235db4ea2067096c3203ad3784224794c17f067bebf4b1001`; the
early-start script SHA-256 is
`5e97d5f786b0d447fee84bce740411b261269481e8287a6a642430218408f348`. The
previous UI is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-215917-94407` (previous
SHA-256
`d78923c76153a9c92574f3df17f62c1d85731c6cef6ece35c46cdda34aaa05d0`).
Wi-Fi helper and early-start-script rollback copies remain alongside their
installed files with the same deployment suffix.

The device-specific Gambatte remap remained SHA-256
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`; the
deployer verified it unchanged. GB/GBC profiles and the active/runtime
controller profile also matched their pre-deploy hashes. The known automatic
checkpoint remained SHA-256
`8d6c0c9ffd5dd9e153ec8ee2562a521a67a0d12b94e26b0c6fe9382e6b435cfa`;
six native/automatic save files totaling 196,386 bytes remained present.

Post-deployment, the UI and hardware service, ConnMan, and SSH were active.
The two KiddOS units reported `NRestarts=0` (the service restarts were the
intentional deployment actions). The UI PID stayed constant across a
12-second stability window; its startup log showed all catalogs and artwork loaded.
ConnMan remained online with Wi-Fi powered and connected. `/storage` and
`/storage/roms` were writable with 4.0 GiB and 20.0 GiB free, respectively.
No priority errors were found in the last ten minutes. The boot ID was
unchanged, so Blue was not rebooted. No game or media playback was started.
Blue is running KiddOS after startup; a visual screen inspection was not
performed, so normal Home appearance and interaction remain for owner review.

### Consolidated owner physical acceptance checklist

Please evaluate the deployed experience in one independent session and return
consolidated feedback. Automated evidence above is not physical acceptance.

- Parent Center: PIN entry, incorrect-PIN feedback and retry delay, visible
  A/B navigation, PIN change, Home-return lock, and inactivity lock.
- Content: Direct Play and Choose & Play for Games, Movies, Music Playlists,
  and TV Shows; approval filters and platform filter; bulk-operation scope;
  manual ordering and cancel; new imports hidden until approved; empty fixed
  Home tiles visibly disabled.
- Games: Resume, Fresh Start, confirmed Reset Resume Point and checkpoint
  recreation; Easy Mode master/individual assistance behavior; Original style
  defaults and per-game override reset.
- Sound & Display: maximum volume and brightness, immediate clamp when lowered,
  no automatic increase when raised, mute, rocker controls, and persistence
  through a later normal power cycle if independently authorized.
- Wi-Fi: status, available/saved networks, signal/IP/MAC information where
  available, credential entry, confirmation before forgetting, and offline
  child content. Do not turn off Blue Wi-Fi during this review.
- Appearance and information: all eight themes across representative screens,
  artwork unchanged, readable contrast, and actual Device Information values.
- Phase 3 smoke check: fixed Home/collection layouts and transitions, game
  controller behavior, music track selection/shuffle/repeat, movie/TV controls
  and episode progression, volume/mute/brightness/Home controls, and legacy
  START+SELECT exit behavior.

Record features as physically accepted only after owner feedback is supplied.
No Phase 4 feature is physically accepted yet.

## Limitations and carried release gates

- The new screens and input paths are deployed and compile at ARM64, but have
  not been inspected by the owner at 720×720. Visual clipping, actual theme
  readability, device-specific ConnMan metadata, restriction behavior, and
  setting persistence need physical review.
- Shader capabilities, representative ROMs, and performance are unverified;
  only Original is available. Candidate styles remain deferred until
  validated.
- Phase 3 outstanding items remain open: additional console compatibility,
  independent TV-season acceptance, legacy checkpoint migration behavior,
  music pocket mode, deferred music icon polish, and release endurance.
- Christmas qualification remains open for full movie/episode endurance,
  final storage integrity, release regression, clean firmware build/boot when
  authorized, first-boot identity provisioning, wireless recovery/reboot,
  cold-boot audio, and provisioning/acceptance across all devices.
- Deferred Phase 4/5 scope remains deferred: multiplayer, music pocket mode,
  desktop Media Manager, firmware/kernel development, wireless performance,
  new platforms, and full image construction.

## Decisions made within the approved scope

- Wi-Fi is seeded off only for clean release provisioning. A missing setting
  on existing development Blue means no action, preserving connectivity.
- Brightness cap defaults to 100%, which introduces no new restriction.
- Volume cap retains the pre-existing 40% default; no new restrictive volume
  default was introduced.
- Every per-system visual default remains Original. Candidate effects remain
  unavailable until device validation rather than guessing at installed
  assets or performance.
- The proposed security defaults are implemented as a five-minute inactivity
  lock and five-second delay after five bad PIN attempts.

The previous handoff's Phase 3 acceptance is preserved in
[PHASE3-HANDOFF.md](PHASE3-HANDOFF.md); Phase 2 acceptance remains in
[PHASE2-ACCEPTANCE-2026-12-05.md](PHASE2-ACCEPTANCE-2026-12-05.md).
