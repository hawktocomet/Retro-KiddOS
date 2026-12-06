# KiddOS Christmas 2026 — Phase 4.5 handoff

**Prepared:** December 6, 2026
**Branch:** `release/christmas-2026`
**Starting commit:** `7cdcd5f07b14d519ebfb556813e298798f270632`
**Final implementation commit:** `73d8af8fa1b2061a194679d0b938709577d40cf7`
**Implementation commits:** `9546ec5` (playback semantics), then `73d8af8`
(music presentation and documentation). The final handoff update is committed
after these implementation commits.

Phase 4.25 remains physically accepted: the owner reported that all nine
acceptance checks passed and that everything works great. Phase 4.5 changes
have not received physical acceptance. Automated tests, host-rendered previews,
and builds are recorded separately from that acceptance.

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

Both the initial bounded SSH probe and the single final retry timed out.
Deployment is blocked. No component was installed, no remote storage or
service state was checked, and no device checksum or new device rollback copy
is claimed. Existing device rollback artifacts were not touched. The accepted
Phase 4.25 UI checksum is historical baseline evidence, not a current device
read. The local ARM64 build script retained its prior build at
`../Build-Workspace/build/arm64/kiddos-ui.pre-build-20261206-000506`.

The hardware service has no Phase 4.5 code changes and is not part of this
deployment. On reconnect, deploy the UI incrementally with
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`, verify installed checksums and remap
preservation, then check writable storage, KiddOS services, and stable Home.

## Outstanding limits

- Blue deployment and remote health remain unverified because SSH timed out.
- Pocket Mode and physical power-switch behavior remain unverified and
  unimplemented.
- Subjective music visual acceptance, actual media artwork/metadata, playback
  on Blue, and checkpoint behavior on the device await the owner.
- No unattended audio playback was performed.
- No game, movie, TV, native save, resume checkpoint, parent setting, Wi-Fi,
  or controller-remap data was changed.

## Consolidated physical acceptance checklist

- Start, pause, resume, and leave/reopen a playlist; confirm the session
  resumes at its last track and position.
- Select the currently checkpointed track and another track from Track
  Selection; confirm each begins at zero and playback continues while
  browsing.
- Confirm L/R, natural progression, shuffle, repeat, and pause/resume start
  or preserve positions as described above.
- Review album artwork, long title/artist truncation, missing metadata, time
  labels, progress, previous/next glyphs, shuffle/repeat states, current-track
  badge, and selected row across the device's theme choices.
- Confirm existing volume/mute controls, automatic dimming, Home exit, and the
  normal power-switch behavior remain intact.
- Treat Pocket Mode as pending; do not use it as an implemented feature in
  this build.

## Phase 5 handoff

Preserve the existing `music-state` directory and playlist paths, which
currently determine state-file identity. The session checkpoint format remains
`KIDDOS_MUSIC_STATE_V1` and does not need a migration. Do not turn it into
per-track resume state. Media Manager content installation must maintain the
existing sidecar/embedded/playlist artwork resolution contract and should not
rewrite playback options or session state when syncing artwork or track
metadata.
