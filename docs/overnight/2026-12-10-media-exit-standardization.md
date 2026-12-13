# Media Exit Standardization — December 10, 2026

## Implementation

- Removed the face-button exit action from the shared movie/TV evdev controls.
  Pause/resume, seeking, held-seek, track navigation, presentation cycling,
  playback progress, and the shared Select-hold exit path remain in place.
- Music Now Playing no longer maps B to Home. B in Track Selection returns to
  the previous music screen while the playlist keeps playing.
- Updated the music header and shared movie/TV overlay hints to show the Select
  hold exit. Video pause/play text remains state-aware; Pocket Mode remains in
  the music header. B remains Back within menus and is not a playback exit.
- Movies and TV now use the shared Select-hold visual state, including the
  accepted 300 ms activation delay, smooth progress, immediate cancellation,
  and reset on release. Music uses the same policy through the application
  loop during normal playback; Pocket Mode suspends the hold and hides its
  progress until a fresh press after the display is restored.
- Corrected the MPV footer mapping: D-pad seeks; on TV, L/R changes episodes.
  A remains state-aware Pause/Play, Y changes the presentation mode, and Select
  Hold exits. TV's extra L/R hint uses the existing unused right edge of the
  footer; the approved overlay layout remains intact. The music header shows
  Select Hold Exit and Pocket Mode during normal playback. In Pocket Mode it
  shows only L/R Tracks and the switch to Wake Screen.
- Updated the active input and architecture references.

## Verification

- Passed focused Select-hold policy, media gamepad/overlay, shared-header,
  navigation-controller, MPV pause indicator, music controller/workflow,
  MPV launch argument, and movie resume regression tests.
- Generated 16 actual 720×720 Movie/TV previews across all eight themes and
  reviewed the Blue theme examples. They show D-pad Seek, A Pause/Play, Y View,
  Select Hold Exit, and TV-only L/R Episode without clipping:
  `~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/media-playback-hints-20261210/`.
- ARM64 cross-build passed. Active UI SHA-256:
  `2a32fc7e76cce015dc4f2c4d2b1bfc83f22020dd8a63fca7744b3e254454738d`.
- Host disk available after build: 36 GiB.

## Deployment status

Physical acceptance of the 50-game front box-art update at generation
`20261211T012400Z-boxart` has passed. This acceptance covers the artwork only;
media exit behavior below still awaits owner review.

The playback corrections were deployed to Blue through the persistent updater
at generation `20261210-214534-148028`. The previous UI was retained at
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-214534-148028`, and the
prior authorized manifest is
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-214534-148028`.
To roll back the latest runtime generation over SSH:

```sh
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261210-214534-148028
systemctl restart kiddos-runtime-integrity.service
systemctl restart kiddos-home.service
```

The updater verified all 95 authorized runtime files and the active UI hash.
Home, runtime integrity, hardware controls, ConnMan, and SSH are active; both
storage mounts are present, Wi-Fi is online, and no MPV or RetroArch process is
running. Blue was left at Home. The later Pocket Mode correction is physically
accepted at generation `20261210-222526-150403` (see
[`2026-12-11-music-pocket-select-hold-correction.md`](2026-12-11-music-pocket-select-hold-correction.md)).
This does not by itself close the broader Christmas release acceptance gates.
