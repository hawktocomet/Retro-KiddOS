# KiddOS Christmas 2026 — Phase 4.5 handoff

**Prepared:** December 6, 2026
**Final status:** Formally accepted and frozen by the product owner on Blue,
December 6, 2026. All 18 consolidated Phase 4.5 checks and the six final
pocket-lock checks passed. No additional runtime change is authorized by this
closeout.
**Branch:** `release/christmas-2026`
**Phase 4.5 initial starting commit:** `7cdcd5f07b14d519ebfb556813e298798f270632`
**Phase 4.5A final implementation commit:** `6b915df` (vertical music list
and transport icons).
**Implementation commits:** `9546ec5` (playback semantics), `73d8af8` (music
presentation), `9f943fb` (Phase 4.5A controls), and `6b915df` (final music
interface refinement).
**Phase 4.5B starting commit:** `b849924015d408192784786bb9fe27e728f936a3`.
**Phase 4.5B implementation commit:** `e5292d8ce1db47782470272c242509d525f3d63e`.

**Current Christmas direction — December 11, 2026:** Phase 4.5's accepted
functionality remains frozen absent a reported regression. Its historical
three-device/final-image gates are superseded by the current two-device
Blue/Purple physical acceptance plan in
[`CURRENT-PRODUCT-DIRECTION-2026-11-30.md`](CURRENT-PRODUCT-DIRECTION-2026-11-30.md)
and [`overnight/2026-12-11-christmas-release-acceptance.md`](overnight/2026-12-11-christmas-release-acceptance.md).
Green becomes the post-Christmas development device; Media Manager and
independent factory-image development are deferred.

Phase 4.25 remains physically accepted: the owner reported that all nine
acceptance checks passed and that everything works great. The owner physically
reviewed the original Phase 4.5 music build and confirmed track restart/resume,
Track Selection appearance, volume, mute, and Home rocker behavior. On
December 6 the owner reviewed the following Phase 4.5A deployment and reported
that existing music functionality remained intact and that B no longer exits
Now Playing as intended. The final list and icon refinements were subsequently
reviewed and accepted. The owner confirmed that music playback, navigation,
artwork, track selection, shuffle, and exit behavior work as expected. The
owner also physically accepted backlight shutdown/restoration with the stock
kernel and corrected DTB, the automatic timeout behavior, and the final
pocket-lock behavior. Automated checks and builds are recorded separately
from physical acceptance.

## Music playback semantics

The previous behavior came from applying the playlist's saved checkpoint in
the generic `playTrack()` path. Because that checkpoint stores one track path
and position per playlist, deliberately selecting that same track could seek
back to its old session position. Playlist reopening and intentional track
changes were not separate workflow operations.

The workflow now applies the existing V1 checkpoint only when opening a
playlist session. Explicit track selection, previous/next, shuffle, natural
progression, and sequential or shuffled wrap start the destination at zero.
Pause/resume remains the current MPV session and preserves its live position.
Leaving a playlist saves the last active track and position; reopening
resolves the stored path against the current track list. Missing or removed
checkpoint tracks fall back to the first available track at zero. Playlist
identity, checkpoint format, and track order are preserved. Final playback
always loops; repeat UI, toggle, and persisted state were removed. Current
experience settings and per-playlist options store shuffle only; legacy repeat
values are ignored during migration.

The future Media Manager should preserve
`/storage/.config/kiddos/music-state/`. Its per-playlist `.conf` file is a
single session checkpoint, not per-track resume data; separate V2 `.options`
files hold shuffle only. The current state filename uses FNV-1a 64-bit of the
canonical playlist directory path, and the V1 checkpoint stores the absolute
track path. Preserve the checkpoint and shuffle preference during media sync.

## Music visual changes

The accepted Now Playing screen uses large framed cover art, independently
reserved title and artist regions, elapsed and duration labels, an
informational progress bar, and five evenly spaced footer controls: Shuffle
(X), Previous (L), Play/Pause (A), Next (R), and Tracks (START). Shuffle is the
only playback toggle; its active state is visibly highlighted. Y has no music
action. Track Selection is a smoothly scrolling vertical artwork list with a
separate current-track indicator and clear selection row. Long text is fitted
to its reserved region, missing artist metadata uses “Unknown artist,” and
artwork resolves from sidecar, embedded art, then playlist cover fallback.
The controller avoids repeated artwork extraction during playback.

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

## Music Pocket Mode investigation and implementation

The first read-only SSH attempt to Blue failed with no route. A later bounded
inspection through `PRIVATE_DEVICE_ALIAS` connected to the device without changing device
state. `/proc/bus/input/devices` identified `rk8xx_pwrkey` as `/dev/input/event0`
with `KEY_POWER` capability and the separate GO-Super Gamepad on `event1`.
Installed logind configuration reports `HandlePowerKey=suspend`. The existing
backlight exposes `brightness=10`, `max_brightness=99`, and `bl_power=0`; the
saved logical brightness is 10% and the current parent maximum is 50%. The
hardware-service unit is transient with `Restart=always`, a two-second restart
delay, and control-group process cleanup. These are read-only findings; raw
short/long event timing and the physical blank/unblank result still require the
owner's test after deployment.

The implementation adds a music-session-scoped `EVIOCGRAB` on the named power
key input node. It does not modify global logind policy. Brief press/release
events under 1.5 seconds toggle a separate pocket state; a hold at or above
1.5 seconds requests the observed normal `systemctl suspend` action. Pocket
Mode writes `bl_power=4` and leaves persisted logical brightness separate.
Display restoration writes the current brightness clamped by the parent limit
before setting `bl_power=0`. Volume/mute and Home handling stay in the existing
hardware service. The UI filters face buttons and D-pad events only while
Pocket Mode is reported, while L/R and the independent deliberate exit chord
remain usable.

The power-key descriptor is released on music exit, UI control-socket loss,
session heartbeat expiry, service shutdown, or device disconnect. Backlight
restoration runs on those paths; service startup also reapplies persisted,
parent-limited brightness and unblanks after an unclean termination. The
service's existing session heartbeat bounds recovery from an abrupt UI exit.
Physical validation is still required to establish that this device's
short/long switch behavior and `bl_power` implementation match the intended
experience. The power-key test must not leave Blue pocketed or suspended.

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
reused without rebuilding. The persistent SSH alias `PRIVATE_DEVICE_ALIAS` resolves to
`PRIVATE_DEVICE_ENDPOINT` and connected to Blue. The incremental deployment used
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
physical review. The owner subsequently accepted the Phase 4.5A music player;
that acceptance is recorded at the top of this handoff.

## Outstanding limits

- Phase 4.5A's vertical list, playback controls, navigation, artwork, and
  shuffle/repeat behavior are physically accepted by the owner.
- The owner later physically accepted all eight Pocket Mode checks on Blue for
  generation `20261210-222526-150403`; see the current Select-hold acceptance
  record in [`docs/overnight/2026-12-11-music-pocket-select-hold-correction.md`](overnight/2026-12-11-music-pocket-select-hold-correction.md).
- No unattended audio playback was performed.
- No game, movie, TV, native save, resume checkpoint, parent setting, Wi-Fi,
  or controller-remap data was changed.

## Consolidated physical acceptance checklist

- Phase 4.5A music playback, Track Selection, artwork, shuffle/repeat, and exit
  behavior are accepted. Repeat those only if a new defect appears.
- Pocket Mode's eight current checks are accepted for generation
  `20261210-222526-150403`; do not repeat them without a reported regression.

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

Blue was reached using the persistent `PRIVATE_DEVICE_ALIAS` SSH alias, which resolves
to `PRIVATE_DEVICE_ENDPOINT`. Incremental deployment used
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
was pending at that point; the owner later accepted the music display and list
interaction as recorded above.

No game, movie, TV, native save, resume checkpoint, parent setting, Wi-Fi
preference, installed track, attribution, or controller-remap data was
modified during that deployment. At Phase 4.5A closeout, Pocket Mode and Phase
5 had not yet started.

### Phase 4.5A accepted behavior

The owner subsequently physically accepted the Phase 4.5A music experience.
The following behaviors are recorded for regression context:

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

Phase 4.5B implements Pocket Mode; the first physical review passed music and
control behavior but failed display-off. The correction and targeted retest
status are recorded below. Do not begin Phase 5 without explicit
product-owner approval.

## Phase 4.5B — Music Pocket Mode

**Starting commit:** `b849924015d408192784786bb9fe27e728f936a3`.
**Implementation commit:** `e5292d8ce1db47782470272c242509d525f3d63e`.
**Status:** Implemented, host-tested, ARM64-built, and deployed to Blue.
The first physical Pocket Mode review was partial: music and controls worked,
but the display did not turn fully off. A focused hardware-service correction
is documented below and awaits the owner's targeted physical retest. Phase
4.5A music behavior is physically accepted and was not redesigned.

### Blue hardware findings

Read-only inspection through `ssh PRIVATE_DEVICE_ALIAS` reached the device. The dedicated
power input is `/dev/input/event0`, named `rk8xx_pwrkey`, with `KEY_POWER`
capability; `GO-Super Gamepad` is a separate `event1`. `/etc/systemd/logind.conf`
sets `HandlePowerKey=suspend`. The backlight exposes `brightness`,
`max_brightness`, and `bl_power`; before and after deployment the display was
unblanked (`bl_power=0`), with saved brightness 10% under a parent maximum of
50%. The device reports `max_brightness=99`. Raw press/release timing and the
physical result of `bl_power=4` still require the owner's test.

### Pocket Mode display-off defect follow-up — 2026-12-06

The owner's physical review confirmed Pocket Mode activation, uninterrupted
music, intended controls, and filtering of unintended controls; the display
remained lit. The UI does not send a display-off command: it sends the existing
`MUSIC_ACTIVE` heartbeat, while the hardware service claims `rk8xx_pwrkey`,
receives `KEY_POWER`, and writes the backlight sysfs controls directly. The
service journal showed a successful write to `bl_power=4`, followed by an
unnecessary write of saved brightness `10`, then a music inactivity write of
brightness `1` while still pocketed. During a synchronized read-only capture,
the values were `bl_power=4`, `brightness=1`, and `actual_brightness=1`.

The node was the device's only backlight (`/sys/class/backlight/backlight`,
driver `pwm-backlight`, type `raw`). Its `bl_power` and `brightness` attributes
were root-owned and writable, and the service process ran as UID 0. No write
failure appeared in the service journal. This rules out an incorrect sysfs
path, lack of service permission, or a rejected `bl_power=4` write as the
observed software fault. The late brightness writes conflicted with the power
request and are removed: Pocket Mode now writes only `bl_power=4` on entry;
music timeout and parent-limit updates do not write brightness while pocketed.
The saved, parent-limited logical brightness is still applied before
`bl_power=0` on restoration. Ordinary music timeout dimming is unchanged.

Focused hardware-service tests passed for the Pocket Mode power request,
suppression of timeout and parent-limit brightness writes while pocketed, and
unchanged ordinary timeout behavior. The ARM64 service built successfully
(SHA-256 `9080b2f4c174f3092d98858b5455b73a5820ba8c8249b37787985a5902af2586`).
The focused suite was `make -C device/hardware-service BUILD_DIR=... test`;
all hardware-service tests passed. The service was cross-built with
`aarch64-linux-gnu-g++`.

The correction was incrementally deployed using
`KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS` and `KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. The
installed hardware-service SHA-256 matches the ARM64 artifact above. The
previous service remains at
`/storage/.config/kiddos/retropixel-server.pre-deploy-20261206-112808`. The UI
was not replaced and remains SHA-256
`b21d3b3879f226c57892263a7fbf9c3dd2805472ec6585e905a67165fae6980b`; the
Gambatte remap remains
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`.
After deployment, UI, hardware, and ConnMan services were active with zero
reported restarts; `/storage` remained writable with 4.0 GiB available. The
service restored `bl_power=0` and logical brightness 10%. No reboot, suspend,
or media playback was initiated by us. The UI component was left in place.
The remaining physical check is that a brief power press now leaves the panel
fully dark beyond the former 15-second timeout and that a second brief press
restores it. `bl_power=4` readback alone does not prove that the panel is
optically off.

### Implementation and recovery

The existing hardware service claims only the named power-key evdev node with
`EVIOCGRAB`, only while its music heartbeat lease is active. A press shorter
than 1.5 seconds toggles Pocket Mode on release. A hold of 1.5 seconds invokes
the currently observed normal `suspend` action. Outside music, the descriptor
is not claimed and logind's global configuration is untouched. Pocket Mode
uses `bl_power=4`; it does not use suspend to turn off the display, does not
change audio policy, and does not write the user's logical brightness down.
Restoration writes the current logical brightness clamped by the live parent
maximum before unblanking.

The hardware service reports pocket state to the UI. While pocketed, face
buttons and D-pad events are discarded; L/R shoulders pass through. The
existing hardware volume, mute, and Home gesture paths remain active, and the
separate legacy exit-chord monitor remains available. Ordinary input does not
call the normal display-wake path while pocketed.

Music exit, playback/session lease expiry, UI control-socket loss, power-input
disconnect, and service shutdown restore the display and release the evdev
grab. The transient service restarts after unexpected termination; startup
reapplies persisted parent-limited brightness and unblanks. This gives an
unclean service failure a two-second restart recovery path. If the UI exits
unexpectedly, its existing heartbeat lease is bounded to 20 seconds.

### Verification and builds

- All 29 `device/working-ui/tests/run-*.sh` scripts passed.
- `deploy_kiddos_ui_incremental_test.sh` passed, including remap-preservation
  behavior.
- Shared hardware-control tests passed, including Pocket Mode transitions,
  long-hold dispatch, input filtering, session exit, and restart recovery.
- Host hardware-service build and tests passed, including existing brightness
  limit tests for immediate lowering and no automatic increase when raised.
- Full host CMake UI build passed.
- ARM64 UI build passed; SHA-256:
  `b21d3b3879f226c57892263a7fbf9c3dd2805472ec6585e905a67165fae6980b`.
- ARM64 hardware-service build passed; SHA-256:
  `dee56633bc9d87ef6e15dbd506b2c7044565b6b11a0953559f648f4d3947095d`.
- Host and ARM64 service build outputs are retained under
  `../Build-Workspace/build/phase4.5b/hardware-host/` and
  `../Build-Workspace/build/phase4.5b/hardware-arm64/`.
- `git diff --check` passed. No rendered screen change was made.

These checks validate software policy and compilation. They do not prove the
switch event timing, that the physical panel fully powers down, or that music
is uninterrupted on the device.

### Blue deployment and health

Incremental deployment used `KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS` and
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. The hardware service was installed first;
the UI deployer then transferred only the changed UI executable and skipped 27
unchanged managed files. Deployed checksums match the builds above. Rollback
copies are retained at:

- `/storage/.config/kiddos/retropixel-server.pre-deploy-20261206-110431`
- `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261206-110448-123063`

The Gambatte remap SHA-256 remains
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`. The GB
and GBC profiles remain
`32b3e53ce1591d78815244b5123775fbd8dbc1f1330b2555e88da982493f47db`; the
controller profile remains
`0b0a9ad427fb564a9f84771685c7150536fea74e8bb18e491242ab282b5549f6`.
No device content, game saves/checkpoints, parent settings, Wi-Fi state, or
controller mappings were changed.

Postflight found `kiddos-ui.service`, `kiddos-hardware.service`, and ConnMan
active; no service errors in the bounded post-deploy journal query; `/storage`
writable with 4.0 GiB free; and the UI process alive in its standard startup
flow with no MPV playback process. The display remained unblanked at brightness
10. No audio was started. A visual screen capture was not taken, so Home's
appearance and Pocket Mode remain physical checks.

### Physical acceptance checklist

The former display-off check was superseded by the owner's report that all
eight Pocket Mode checks passed on Blue at generation
`20261210-222526-150403`. Pocket Mode is accepted for that generation; do not
repeat the check without evidence of a regression.

Do not hold the power switch during this brief-toggle review: a hold of at least
1.5 seconds deliberately invokes Blue's currently configured suspend action.
Long-hold behavior has automated policy coverage but has not been physically
tested in this deployment. Do not leave Blue pocketed or suspended.

## Phase 5 handoff

Preserve the existing `music-state` directory and playlist paths, which
currently determine state-file identity. The session checkpoint format remains
`KIDDOS_MUSIC_STATE_V1` and does not need a migration. Do not turn it into
per-track resume state. Media Manager content installation must maintain the
existing sidecar/embedded/playlist artwork resolution contract and should not
rewrite playback options or session state when syncing artwork or track
metadata.

## Phase 4.5B diagnostic-only Pocket Mode build — 2026-12-06

The hardware service now emits flushed `POCKET_DIAG` journal lines for each
captured `KEY_POWER` press/release/repeat, with the evdev timestamp, service
receipt timestamps, press duration, policy decision, one-second guard result,
action, and pocket state. It logs Pocket Mode transitions and causes, music
session end and restoration causes, relevant brightness/Home/mute input
handlers, and every brightness or `bl_power` sysfs write. Each write records
its handler and reason plus pre/post readback of `bl_power`, `brightness`, and
`actual_brightness`.

This build adds no control or brightness behavior. The existing `bl_power`
implementation and one-second short-press guard remain unchanged. Music
playback, the UI, controller mappings, and other device settings were not
modified. `actual_brightness` is recorded as returned by the driver and should
not be treated as an optical measurement.

Host hardware-service tests and the shared-control tests passed. The host
service compiled successfully. The ARM64 artifact is
`../Build-Workspace/build/phase4.5b/diagnostic-arm64/retropixel-server`,
SHA-256 `b18ba9eb02410efa8f39c0e0e079be1268c7246a7ce6d5d44a47f4b749fc8058`.
The deployment used `KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS` and
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. Blue's installed hardware-service hash
matches the artifact. The prior binary remains at
`/storage/.config/kiddos/retropixel-server.pre-deploy-20261206-122442`.

Post-deployment checks found hardware, UI, and ConnMan services active;
`/storage` writable with 4.0 GiB available; and the display restored at
`bl_power=0`, brightness 10. The UI checksum stayed
`b21d3b3879f226c57892263a7fbf9c3dd2805472ec6585e905a67165fae6980b`. The
Gambatte remap checksum matched its pre-deploy value
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`. No
MPV process was running; no playback, reboot, or suspend was initiated.

The owner completed the brief-toggle diagnostic sequence. The bounded journal
capture on Blue (13:31:54–13:32:32 EST) contains two music sessions. In the
first session, the service saw five complete short power-key cycles: enter at
159 ms, accepted restore 1.677 s later at 178 ms, a guard-suppressed cycle 848
ms after that at 178 ms, accepted enter 2.558 s later at 231 ms, then accepted
restore 1.575 s later at 243 ms. The accepted transitions each performed the
expected `bl_power=4` or brightness-then-`bl_power=0` writes; each write
succeeded and its readback matched. The trace cannot determine whether those
extra complete cycles were separate physical presses or electrical events.

The later session was a clean entry/restore pair: a 320 ms press entered
Pocket Mode and wrote `bl_power=4`; 4.174 s later a 292 ms press was accepted
as restore and wrote brightness 10 followed by `bl_power=0`. No other
brightness or backlight-power write occurred between those transitions. The
Home rocker ended the music session after restoration. Current readback is
`bl_power=0`, brightness 10, and `actual_brightness=10`; hardware, UI, and
ConnMan remain active. This confirms the service's event decisions and sysfs
sequence, but does not prove the optical display state. The owner has not yet
reported whether the display visibly went dark on entry. Do not change the
guard or display path from this trace alone.

## Phase 4.5 final integration — 2026-12-06

The owner physically accepted three repeated backlight off/on cycles using the
LDO1 regulator-ownership Linux DTB correction. Each off period was confirmed
visually with KiddOS music still playing; each restoration was confirmed, and
the final two cycles also passed together. The software readbacks matched each
write. This verifies the DTB correction with the then-installed explicit
Pocket Mode kernel. The owner subsequently passed all 18 physical acceptance
checks on Blue with the original stock kernel and corrected DTB, superseding
the earlier stock-kernel validation gate.

The physical root cause is the dedicated `vcc_bl` LDO1 supply ownership. The
Linux DTB assigns that supply to `pwm-backlight`, allowing the stock kernel's
existing `bl_power=4` regulator path to physically extinguish the display.
KiddOS does not need custom PWM/pinctrl behavior or a modified kernel. Keep the
corrected Linux DTB and restore the original stock KERNEL/KERNEL.md5 pair; do
not carry the experimental explicit-Pocket-Mode kernel into the release
solution. The U-Boot DTB and unrelated firmware files stay unchanged.

During an active music screen, the hardware service now dims to hardware
brightness 1 after 10 seconds of inactivity and switches off the backlight at
15 seconds and locks ordinary UI input. Ordinary controls do not wake the
display: L/R, volume, and mute remain functional while pocketed; face buttons,
D-pad, START, and SELECT are ignored. A short power press restores the saved
logical brightness clamped to the current parent maximum and restarts the
inactivity timer; a 1.5-second hold dispatches the configured system power
action. The Home rocker stops music, restores the display, and returns Home.
Music exit, heartbeat expiry, UI socket loss, input disconnection, service
shutdown, and service startup all restore/unblank the display through the
existing hardware service lifecycle.

The Now Playing footer has five equally spaced controls: Shuffle (X), Previous
(L), Play/Pause (A), Next (R), and Tracks (START). Y has no music action.
Sequential and shuffled playback both wrap indefinitely; repeat UI, toggle,
and persistent state are removed. Existing V1 experience and music-options
files retain shuffle and are upgraded to V5/V2 respectively; the obsolete
repeat value is ignored, and rollback copies are retained before replacement.
The V1 listening-session checkpoint remains unchanged.

### Final software verification

- Hardware-service host suite: passed, including the 10/15-second timeout,
  activity wake, restoration retry, parent brightness clamp, and pocket display
  policy tests.
- Shared pocket input tests: passed, including short/long power behavior,
  shoulder availability, and blocking face buttons, D-pad, START, and SELECT.
- Music workflow tests: passed for checkpoint resume, pause/resume, explicit
  selection, natural progression, sequential and shuffled wrap, and migration
  from legacy shuffle/repeat options.
- Experience migration tests: passed for V1–V4 inputs, preserved collection
  order and Direct Play behavior, V5 output, and retained `.pre-v5` copies.
- Music controller, navigation, Parent Center content, five-row track-list,
  five-control layout, and architecture regressions: passed.
- Host-rendered 720×720 music previews were regenerated and inspected.
- ARM64 UI SHA-256: `9da9dd2121e65feda873b0c8a8c1327a2ff0cba3f67b1fdf2371c824ef673e5d`.
- ARM64 hardware service SHA-256:
  `d54cf177c8affa3e89b73c059f1a3f68886cf663c8bdfb7c5ed6c9712d2bee51`.

### Blue deployment and stock-kernel validation

The UI and hardware service were incrementally deployed to Blue using
`KIDDOS_DEVICE=PRIVATE_DEVICE_ALIAS` and `KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. The UI
deployer transferred one changed executable and skipped 27 unchanged files.
Installed checksums match the artifacts above. Rollback copies are:

- UI: `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261206-201139-328937`
- Hardware service:
  `/storage/.config/kiddos/retropixel-server.pre-deploy-20261206-201128`

Blue's V4 experience configuration migrated to V5, retaining a `.pre-v5`
copy. The controller remap remains SHA-256
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`.

The experimental explicit-Pocket-Mode kernel was replaced with the original
stock kernel only; the validated Linux DTB and U-Boot DTB were left unchanged.
After reboot, Blue reports Linux 4.4.189 with the stock image's kernel build
identity. `KERNEL` SHA-256 is
`3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`, and its
`KERNEL.md5` file SHA-256 is
`ae08fb5a42cf9df41944d5125ab31ee6c7aada093e207c63fb13f82e49d1210b` with the
expected `bea10d7b219521f0e47b64199b1b3921  target/KERNEL` entry. The corrected
Linux DTB SHA-256 remains
`72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782`.
The replaced experimental kernel and matching MD5 remain on Blue as
`/flash/KERNEL.pre-stock-20261206` and
`/flash/KERNEL.md5.pre-stock-20261206`, and independently on the workstation
under `../Build-Workspace/build/phase45-final-20261206/rollback/`.
The known-good original Linux DTB and offline rollback instructions remain at
`build/backlight-investigation-20261206/deployment-rollback-ldo1-dtb-20261206/`.

Following the reboot, SSH through `PRIVATE_DEVICE_ALIAS` succeeded. The UI, hardware,
ConnMan, and SSH services were active; `/storage` was writable with 3.9 GiB
available; `/flash` was mounted read-only; and `bl_power=0`, brightness 50,
actual brightness 50. The regulator summary showed the `vcc_bl` consumer.
No music was started automatically. These are software and boot checks only.
The owner later visually confirmed normal display operation, brightness
behavior, and repeated physical backlight shutdown/restoration on this original
stock-kernel and corrected-DTB pairing as part of the 18 passed checks. The
separate volume interruption and pocketed mute corrections below still need
targeted physical verification.

DTB scope note: this candidate was made from Blue's then-installed Linux DTB.
Relative to that exact baseline, its semantic changes are the LDO1 regulator
rename/consumer handoff from the panel node to `pwm-backlight`. Compared with
the pinned stock-image DTB used by `tools/release-image/build.sh`, the candidate
also carries the earlier Blue PWM polarity and ascending brightness-table
changes (`pwms` flags 1 and levels 1..99 rather than stock flags 0 and levels
99..1). The owner passed the physical brightness and Pocket Mode checks using
the stock kernel with this candidate. The candidate remains outside the
release image builder until the focused volume/mute corrections below are
physically accepted. No release image was built.

### Final physical acceptance and focused audio corrections

The owner reports that all 18 Phase 4.5 physical acceptance checks passed on
Blue with the original stock kernel and corrected Linux DTB. This includes
Pocket Mode backlight shutdown/restoration, continuous music, and the
pocketed START+SELECT and Home-rocker exits; both exit paths remain unchanged.

The owner also heard a brief interruption during music when using volume
up/down. The cause was `AudioOutputPolicy::outputPlan()` muting the shared ALSA
PCM guard for every adjustment, even when the playback route was already open.
For a live, nonzero gain change on an active route, the policy now writes and
verifies only the parent-capped mixer value. Route setup, mute, zero-volume
silence, and failure handling retain the guarded fail-safe sequence. This
preserves the maximum-volume policy while avoiding an intentional PCM gate on
ordinary music volume changes.

The inward volume rocker mute toggle is now rejected while Pocket Mode is
active. The event still reaches the existing Home gesture recognizer, so the
accepted Home-rocker exit continues to work. Normal mute behavior outside
Pocket Mode is unchanged. Focused host regressions pass; this narrow correction
is host-tested, ARM64-built, and deployed to Blue. The host hardware-service
suite (`make -C device/hardware-service test`) and shared control regressions
(`bash device/shared/tests/run-shared-control-tests.sh`) passed, including live
gain adjustment under the parent cap, zero-volume silence, fail-closed routing,
pocketed mute suppression, and preserved Home gesture coverage. The host
service SHA-256 is
`91d889c55c123afd2e92388d816a661ef5dc9072fc5bfa709a07608740b9fdf5`; the
ARM64/deployed SHA-256 is
`48d2088169b7b9ad2f6082c74ec4db5ba5b31527710fb2ad25ce3d45616e2792`.

The incremental hardware-service deployment used `PRIVATE_DEVICE_ALIAS` with
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. Its rollback copy is
`/storage/.config/kiddos/retropixel-server.pre-deploy-20261206-205601`.
Installed checksum matches the ARM64 artifact. UI, hardware, ConnMan, and SSH
are active; storage is writable with 3.9 GiB available; the Gambatte remap
remains SHA-256 `2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`;
and the display is restored at `bl_power=0`, brightness 69, actual brightness
69. No music process was running at final check. That deployment's focused
physical verification was pending when the latest owner feedback arrived.

### Pocket-locked exit correction — 2026-12-06

The owner confirmed all 18 base physical checks passed on Blue with the
original stock kernel and corrected DTB, including the deliberate START+SELECT
and Home-rocker exits while pocketed. The final requested correction now
disables both exits while pocket locked. The short power press unlocks first;
Home gesture state and the pending music Start gate are cleared on lock. The UI
flushes queued button/hat input, disables the independent evdev chord monitor,
drains its queue on unlock, and discards its first unlocked poll so held chord
buttons cannot trigger a deferred exit. Both exits remain enabled when
unlocked. Long power behavior, audio and volume handling, automatic timeouts,
backlight control, and display recovery are unchanged.

Focused regressions passed: shared Home gesture reset tests, PocketChordInputGate
lock/unlock-drain tests, existing unlocked double-chord policy tests, shared
volume/mute and pocket input tests, and the full hardware-service host suite.
Architecture tests passed. Host and ARM64 builds succeeded. ARM64 UI SHA-256:
`4115713ab5a4c1615a522e76aee88b3f97da59bf6caea37fd99a40f664970cc1`.
ARM64 hardware-service SHA-256:
`b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24`.

Both components were incrementally deployed to Blue with
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. Current rollback copies are UI
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261206-211202-331713` and
hardware service `/storage/.config/kiddos/retropixel-server.pre-deploy-20261206-211151`.
Installed checksums match. UI, hardware, ConnMan, and SSH are active; storage is
writable with 3.9 GiB available; Gambatte remap checksum remains
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`; the
display is restored at `bl_power=0`, brightness 69, actual brightness 69; and
no music process was active at final check.

The owner reports that all six final pocket-lock checks passed:

1. Home-rocker exit is ignored while pocket locked.
2. START+SELECT exit is ignored while pocket locked.
3. A short power press unlocks Pocket Mode.
4. A fresh Home-rocker hold exits after unlocking.
5. A fresh START+SELECT chord exits after unlocking.
6. A held or queued locked gesture does not trigger a deferred exit after
   unlocking.

The earlier 18 accepted Phase 4.5 checks remain approved, except where these
final pocket-lock rules supersede the prior pocketed-exit behavior. Phase 4.5
is formally accepted and frozen. The final UI and hardware-service artifacts,
deployment checksums, rollback paths, and required follow-up contracts are
consolidated below and in the Phase 5 handoff.

### Frozen backlight artifacts and reproducible DTB correction

The accepted hardware pairing is Blue's original stock Linux kernel and the
Linux DTB with the LDO1 backlight-supply ownership correction. The exact
accepted DTB is retained locally at
`build/backlight-investigation-20261206/candidate-pwm-owned-backlight-linux.dtb`
(SHA-256
`72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782`). The
exact pre-correction source DTB is
`build/backlight-investigation-20261206/control-baseline-20261206/linux.dtb`
(SHA-256
`6344e58484e48881b68f63ed05904f91177ada3c5c3364e723b620eee20c300e`). The
prepared offline rollback copy is
`build/backlight-investigation-20261206/deployment-rollback-ldo1-dtb-20261206/rk3326-rppocket_v6_0-linux.dtb.known-good`
with the same source-DTB checksum and its procedure in the adjacent `ROLLBACK.txt`.
These files live under the ignored investigation/build directory and must be
preserved with the stock-kernel compatibility records.

Reproduction uses the exact source DTB above, not a separately fetched board
tree. Generate a readable baseline with
`dtc -I dtb -O dts -o /tmp/rppocket-base.dts build/backlight-investigation-20261206/control-baseline-20261206/linux.dtb`.
The checksum-recorded candidate DTS is the resulting source after only the
semantic LDO1
consumer handoff recorded in
`build/backlight-investigation-20261206/candidate-pwm-owned-backlight-linux.dts`
(SHA-256 `e86cba5320713a4d705791eb5892a2e5a869fee56b7e17f46b3f005c50f9f20d`):
rename the LDO1 regulator to `vcc_bl`, remove the panel's legacy raw
`backlight2v8_supply` property, and add `power-supply = <&LDO_REG1>` to
`/backlight`. Compile it with
`dtc -I dts -O dtb -o /tmp/rppocket-candidate.dtb build/backlight-investigation-20261206/candidate-pwm-owned-backlight-linux.dts`,
verify the candidate checksum, decompile source and result, and confirm that
the semantic diff is limited to those three properties.
The candidate and DTS sources are checksum-recorded above and in
`INVESTIGATION.md`; the process does not modify PWM polarity, brightness
levels, panel settings, U-Boot DTB, or kernel code.

The accepted stock `KERNEL` SHA-256 is
`3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`; its
matching `KERNEL.md5` file SHA-256 is
`ae08fb5a42cf9df41944d5125ab31ee6c7aada093e207c63fb13f82e49d1210b`. The
independently boot-tested unmodified control-kernel build is SHA-256
`8c6ec83f20af82fd8657f3186210ed63190673d0182550b79d8eaecc404c2aae`. Its
configuration, toolchain manifest, build script, compatibility notes, and
checksums remain in
`build/backlight-investigation-20261206/control-baseline-20261206/`. The
offline rollback restores only the known-good original Linux DTB to
`/flash/rk3326-rppocket_v6_0-linux.dtb`, then syncs and safely unmounts the
boot partition; it does not require SSH or a successful boot and leaves the
stock kernel, U-Boot DTB, other firmware files, and data partitions untouched.
