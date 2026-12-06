# KiddOS Christmas 2026 — Phase 4.5 handoff

**Prepared:** December 6, 2026
**Branch:** `release/christmas-2026`
**Starting commit:** `7cdcd5f07b14d519ebfb556813e298798f270632`
**Final implementation commit:** `6b915df` (vertical music list and transport
icons; this documentation closeout is a separate commit).
**Implementation commits:** `9546ec5` (playback semantics), `73d8af8` (music
presentation), `9f943fb` (Phase 4.5A controls), and `6b915df` (final music
interface refinement).

Phase 4.25 remains physically accepted: the owner reported that all nine
acceptance checks passed and that everything works great. The owner physically
reviewed the original Phase 4.5 music build and confirmed track restart/resume,
Track Selection appearance, volume, mute, and Home rocker behavior. On
December 6 the owner reviewed the following Phase 4.5A deployment and reported
that existing music functionality remained intact and that B no longer exits
Now Playing as intended. The final list and icon refinements in this handoff
are deployed and await a separate physical review. Automated checks and builds
are recorded separately from physical acceptance.

## Music playback semantics

The previous behavior came from applying the playlist's saved checkpoint in
the generic `playTrack()` path. Because that checkpoint stores one track path
and position per playlist, deliberately selecting that same track could seek
back to its old session position. Playlist reopening and intentional track
changes were not separate workflow operations.

The workflow now applies the existing V1 checkpoint only when opening a
playlist session. Explicit track selection, previous/next, shuffle, natural
progression, and repeat launch their destination at zero. Pause/resume remains
the current MPV session and preserves its live position. Leaving a playlist
saves the last active track and position; reopening resolves the stored path
against the current track list. Missing or removed checkpoint tracks fall
back to the first available track at zero. The V1 file format, playlist
identity, shuffle/repeat preferences, and track order are unchanged.

The future Media Manager should preserve
`/storage/.config/kiddos/music-state/`. Its per-playlist `.conf` file is a
single session checkpoint, not per-track resume data; separate `.options`
files hold shuffle and repeat. The current state filename uses FNV-1a 64-bit
of the canonical playlist directory path, and the V1 checkpoint stores the
absolute track path.

## Music visual changes

Now Playing uses a larger framed cover, strong title and metadata hierarchy,
track count, separate elapsed and duration labels, an informational progress
bar, and three centered transport buttons. Previous and next now read as
distinct skip-track controls. Shuffle and repeat have clear active states.
Long text is shortened by UTF-8 character boundaries, missing artist metadata
uses “Unknown artist,” and the controller refreshes artwork only on track
changes. Track Selection retains the accepted artwork grid and adds a visible
“NOW PLAYING” badge to the current track.

The existing artwork contract is retained: track sidecar art is preferred,
then supported embedded art, then playlist cover art. The resolver keeps its
embedded extraction cache; no external artwork download was introduced.

Shared music geometry assertions cover the 720×720 bottom layout. Host-rendered
previews use synthetic geometric cover art and the existing Cabin fonts. The
captures cover all eight shared theme palettes; Blue and Graphite Now Playing
and the Blue Track Selection view were visually reviewed for clipping,
spacing, selection clarity, and contrast. They are layout previews, not device
screenshots or physical validation. Files are kept outside the repository in
the external Build-Workspace:

- `build/phase45-now-playing-theme-0.png` through
  `build/phase45-now-playing-theme-7.png`
- `build/phase45-track-selection.png`

Previews: [Blue Now Playing](../../Build-Workspace/build/phase45-now-playing-theme-0.png),
[Graphite Now Playing](../../Build-Workspace/build/phase45-now-playing-theme-7.png),
[Track Selection](../../Build-Workspace/build/phase45-track-selection.png).

## Music Pocket Mode

Pocket Mode was not implemented or deployed. The device was unreachable over
SSH on the first bounded check, preventing confirmation against Blue of the
power switch's actual short/long input events and whether the installed
`/sys/class/backlight/backlight/bl_power` interface reliably extinguishes and
restores the display. Earlier Phase 3 investigation found
`rk8xx_pwrkey`, systemd-logind handling, and a suspend action on the short
press, but did not validate a screen-only power path. No power-key inhibitor,
input interception, backlight policy, kernel, or device configuration was
changed. The existing normal power handling and automatic dimming remain
active. Morning physical validation is required before implementing this
feature.

## Automated checks and builds

| Check | Result |
|---|---|
| Working UI `tests/run-*-tests.sh` suite | Passed, all scripts |
| Hardware-service policy tests | Passed |
| Shared hardware-control tests | Passed |
| Host CMake build | Passed after final geometry adjustment |
| ARM64 UI build | Passed; SHA-256 `1b3c2d37eb624e675a3edc2f5ee7f64ba397f2d9cea139e8173d712b6bce31ec` |
| Rendered 720×720 previews | Generated and inspected; synthetic artwork only |

## Blue deployment

Blue became reachable during the continuation deployment. The established
incremental deployment ran with `KIDDOS_PRESERVE_GAMBATTE_REMAP=1`: one UI file
was installed and 26 unchanged files were skipped by SHA-256. The hardware
service was unchanged and not deployed. Local and installed UI SHA-256 both
equal `1b3c2d37eb624e675a3edc2f5ee7f64ba397f2d9cea139e8173d712b6bce31ec`.

The Gambatte remap was not transferred and its SHA-256 remained
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`. The
deployment retained the prior UI at
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261206-075804-113032`.
Postflight found both `kiddos-ui.service` and `kiddos-hardware.service` active,
the UI main process running with exit status 0, and `/storage` writable with
4.0 GiB available. The deployer restarted the UI service without rebooting.
The owner confirmed the original deployed Phase 4.5 behavior listed above.
At the time of this deployment note, its physical acceptance was pending. The
owner's subsequent review and the final list/icon refinement are recorded in
the later sections below. No existing media, saves, checkpoints, settings,
Wi-Fi state, or controller mapping was changed.

## Phase 4.5A correction package

**Starting commit:** `2f3f18ac313ad723629841f5d8a4752a4e779a88`.
**Implementation commit:** `9f943fb` (`Refine music controls and prevent accidental exit`).

Now Playing uses separate reserved title and artist regions. The renderer scales
each rendered texture to its own 720×720 bounds, and an empty title/metadata
uses readable fallback text. The previous text footer and shuffle/repeat
phrases are replaced with six conventional icons and physical button badges:
X shuffle, L previous, A play/pause, R next, Y repeat, and START Track
Selection. Enabled shuffle and repeat are highlighted. B is inert in Now
Playing; B from Track Selection returns to Now Playing without changing the
track. Home rocker hold and the legacy exit chord remain the deliberate exits.

Passed focused host regressions: music transport/text layout,
music browser controller, music playback controller, navigation controller,
music artwork resolver, and music workflow. Geometry coverage includes short
and long text metrics, tall-font metrics, empty text, separated title/artist
regions, and control bounds. At that time, the five-track browser test reached
the grid's incomplete final page and verified its current-track badge. The
artwork resolver test confirms playlist-cover fallback when a track has no
embedded artwork. That grid has since been replaced by the vertical list below.

The requested MP3 was downloaded to
`../Build-Workspace/phase4.5a-test-playlist/`, validated with a full silent
decode, and inspected as 44.1 kHz
stereo MP3, 125.0743 seconds, title “Monkeys Spinning Monkeys”, artist “Kevin
MacLeod”. It has no embedded artwork. SHA-256 is
`a5bb345c23849ad0786aa0bc5157a9f2d4039660fe00282e55754d475f36dc14`. Its
`ATTRIBUTION.txt` names the Incompetech source and CC BY 4.0 license. Neither
the MP3 nor attribution file is in the source repository or release image.

The final ARM64 build passed with SHA-256
`915b33637165b323f2bd007d4b5784d3d826c0ff2ae6e88fc5c034269e2ca073`; it was
reused without rebuilding. The persistent SSH alias `kiddos-blue` resolves to
`root@192.168.0.89` and connected to Blue. The incremental deployment used
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`: one UI file changed, 26 managed files were
SHA-skipped, and the device remap remained unchanged. Installed UI SHA-256
matches the build. Rollback is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261206-084017-115204`.

The fifth track and its attribution file are installed in the existing
`/storage/roms/music/playlist 1/` directory. Their installed hashes match the
workstation files. The previous four tracks, playlist cover, and existing
playlist attribution checksums are unchanged. No audio was played. After
deployment `kiddos-ui.service`, `kiddos-hardware.service`, and ConnMan were
active, the UI main process was alive, and `/storage` remained writable with
4.0 GiB available. Visual Home and music behavior are now ready for owner
physical review.

## Outstanding limits

- The owner accepted the previous Phase 4.5A behavior, including B being inert
  in Now Playing. Physical review of the vertical list and revised
  shuffle/repeat icons remains pending.
- Pocket Mode and physical power-switch behavior remain unverified and
  unimplemented.
- No unattended audio playback was performed.
- No game, movie, TV, native save, resume checkpoint, parent setting, Wi-Fi,
  or controller-remap data was changed.

## Consolidated physical acceptance checklist

- Confirm B is inert in Now Playing; B from Track Selection returns to Now
  Playing without changing the current track; Home hold and the legacy exit
  chord remain the deliberate exits.
- Confirm icon/button pairs: X shuffle, L previous, A play/pause, R next, Y
  repeat, and START Track Selection. Check enabled/disabled shuffle and repeat.
- Use the five-track test playlist: reach the fifth row, select it, return to
  earlier rows, and confirm the current-track marker and playlist-cover
  artwork fallback.
- Review long title/artist names, missing metadata, row spacing, and list
  scrolling on the 720×720 display.
- Existing Phase 4.5 checks for track restart/resume, volume, mute, and Home
  rocker are already physically accepted and need not be repeated without a
  new defect. Pocket Mode remains outside this review.

## Phase 4.5A final music interface refinement

**Starting commit:** `f1e8d99674201a14771b2b957f7bf258d45a0a0d`.
**Implementation commit:** `6b915df`.

Track Selection is now a vertical five-row artwork list using the accepted
Parent Center row geometry: 66 px thumbnails, 78 px row bodies, 86 px row
spacing, and a clipped 130 ms eased scroll. A sixth cached row supports smooth
transitions. The list opens at the active track, keeps the selected row visible,
shows title and artist on separate lines, and marks the playing track with a
distinct play-circle indicator. Visible row metadata and artwork are cached.
Track tags are read lazily from ID3 and Vorbis comments. Missing artist text
uses “Unknown artist”; missing track art continues through the established
sidecar, embedded-art cache, and playlist-cover fallback. Long row labels are
measured with the screen font and truncated at UTF-8 boundaries.

Up/Down moves one row at a time; Left/Right does not navigate this vertical
list. A starts the chosen track at zero and returns to Now Playing. B returns
without changing the track, and playback continues in the background. The
current track is selected when the list opens. Existing L/R shoulder controls,
shuffle/repeat behavior, B-inert Now Playing behavior, Home rocker exit, and
legacy exit chord are preserved. Grid pagination and its dedicated page-layout
helper were removed from this screen.

Shuffle and repeat now render Lucide-derived, conventional crossover and loop
geometry through lightweight SDL drawing helpers. Button positions and X/Y
mappings are unchanged; active toggles retain the accent fill and disabled
toggles use muted ink. The Lucide ISC notice is included in source and installed
beside the managed UI assets.

720×720 host-rendered previews use the production list renderer and production
shuffle/repeat icon helpers with representative five-track metadata, long
labels, missing metadata, and the missing-art placeholder. They were visually
inspected for row spacing, clipping, selection/current-track distinction,
icon recognition, and toggle contrast. Artwork is synthetic; these are not
Blue screenshots or physical acceptance:

- [Track Selection list preview](../../Build-Workspace/build/phase45a-preview/phase45a-track-list.png)
- [Now Playing icon preview](../../Build-Workspace/build/phase45a-preview/phase45a-transport-icons.png)

Focused regressions passed: music browser and large-list navigation, music
metadata parsing, track-list geometry/scroll/text fitting, transport layout,
playback controller, navigation/B behavior, artwork fallback, music workflow,
incremental deployment planning, and the existing artwork-grid layout tests.
The host CMake build passed. The ARM64 build passed with SHA-256
`903c759980e390d19679e56f02fbb63739fd62dc17ec56791a1034958e812b76`; the
previous build remains at
`../Build-Workspace/build/arm64/kiddos-ui.pre-build-20261206-091607`.

Blue was reached using the persistent `kiddos-blue` SSH alias, which resolves
to `root@192.168.0.89`. Incremental deployment used
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`: the UI and ISC notice were installed, and
26 managed files were SHA-skipped; 763,864 payload bytes were sent. Installed
UI SHA-256 is `903c759980e390d19679e56f02fbb63739fd62dc17ec56791a1034958e812b76`,
matching the ARM64 artifact. The installed Lucide license SHA-256 is
`f0bdd1a4574499d7203b1f0c92709073ba9aea8d3767e5d0c29daf58e67485d1`. The
owner’s five-track playlist and attribution remain present; no audio was
played. The Gambatte remap SHA-256 remains
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`.
Rollback copies are retained at:

- `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261206-091748-118204`
- `/storage/roms/.kiddos-ui-assets/lucide-icons-LICENSE.txt.pre-deploy-20261206-091748-118204`

Postflight confirmed `kiddos-ui.service`, `kiddos-hardware.service`, and
`connman.service` active; the UI main process is running with exit status 0.
`/storage` is writable with 4.0 GiB available. The service starts the normal
Home flow, but the display was not captured during deployment. Physical review
is pending; automated evidence does not claim Home display, icon usability, or
list interaction as physically accepted.

No game, movie, TV, native save, resume checkpoint, parent setting, Wi-Fi
preference, installed track, attribution, or controller-remap data was
modified. Pocket Mode investigation and Phase 5 were not started.

### Current physical acceptance checklist

- From Now Playing, open Track Selection and confirm the current track is
  selected while music continues.
- Navigate to the fifth track and back through earlier rows. Confirm scrolling,
  selected-row visibility, current-track marker, long/missing metadata, and
  playlist-cover artwork fallback.
- Select a different track with A and confirm it starts at zero and returns to
  Now Playing. Press B in the list and confirm it returns without changing
  tracks; press B in Now Playing and confirm it remains there.
- Check X shuffle, L previous, A play/pause, R next, Y repeat, and START list
  controls. Confirm enabled and disabled shuffle/repeat are visually distinct.
- Confirm Home rocker hold and the legacy exit chord remain the deliberate
  music exits. Previously accepted volume, mute, resume, and track restart
  behavior need not be repeated absent a defect.

Pocket Mode remains deferred and was not investigated. Do not begin Phase 4.5
Pocket Mode work or Phase 5 until the product owner completes this review and
authorizes the next phase.

## Phase 5 handoff

Preserve the existing `music-state` directory and playlist paths, which
currently determine state-file identity. The session checkpoint format remains
`KIDDOS_MUSIC_STATE_V1` and does not need a migration. Do not turn it into
per-track resume state. Media Manager content installation must maintain the
existing sidecar/embedded/playlist artwork resolution contract and should not
rewrite playback options or session state when syncing artwork or track
metadata.
