# Input Controls

This document describes the Phase 3 SDL frontend controls. New platform
profiles and per-core game behavior remain subject to consolidated physical
acceptance on Blue.

## KiddOS frontend

- D-pad: navigate the game carousel and menus.
- A: confirm the selected action.
- B: back/cancel where supported.
- Start: open the system menu.
- Hold Select for two seconds: return to KiddOS Home. A short Select press
  continues to reach the running game normally.
- X: opens individual game settings only inside the PIN-protected Parent Center.
- In parent game settings, choose Resume, Fresh Start, confirmed Reset Resume Point,
  Easy Mode, or Configure Game Assistance. On the assistance list, Up/Down moves,
  A toggles a cheat, L/R selects Recommended/All/Enabled, and B returns.

## During gameplay

Normal game controls are passed to the emulator through the configured
GO-Super Gamepad RetroPad profile. The selected core supplies the usual
system layout: two face buttons for GB/GBC and NES, four face buttons and
shoulders for GBA/SNES, Genesis face/shoulder controls, NGP A/B/Option, and
arcade buttons through FBNeo's RetroPad support. The hardware volume/mute and
brightness/Home events remain owned by KiddOS services; RetroArch fast-forward
and menu shortcuts are disabled in the Kid Mode overlay.

KiddOS handles the two-second Select hold outside RetroArch while forwarding
ordinary short Select presses to the game. Native RetroArch exit shortcuts are
disabled in the Kid Mode runtime configuration.

The Parent Center is opened through the PIN-protected system menu. In the
parent game library, X opens the selected game's progress settings. A parent
can choose Resume, Fresh Start, or Reset Resume Point. Reset requires a second
confirmation and removes only that game's RetroArch automatic resume state and
its validation metadata. Other state files and all native saves are kept.
Unverified or mismatched automatic states are preserved and ignored until the
parent resets that resume point.

## Dedicated music player

- Now Playing: A plays/pauses; B and Y have no music action; X toggles shuffle;
  START opens Track Selection. The D-pad does not seek.
- Now Playing and Track Selection: L/R select the previous/next playing track.
- Track Selection is a vertical artwork list. Up/Down navigates; A selects and
  starts that track from the beginning; B returns to Now Playing without
  changing the track. Playback continues while the list is open.
- During normal Music playback, hold Select for two seconds to stop music and
  return Home while saving the current resume position. This exit is disabled
  while Pocket Mode is active. B does not exit Now Playing. From Track
  Selection, B returns to the prior music screen while playback continues.
- Hardware volume, mute, brightness, and Home controls remain owned by KiddOS.
- Shuffle is off by default and remains a per-playlist preference. Playlists
  always loop in order or through the shuffled sequence; repeat is not shown,
  configurable, or persisted. Legacy repeat flags are discarded during
  configuration migration.
- During music, inactivity dims the screen after 10 seconds and powers off the
  backlight and locks ordinary controls after 15 seconds. A short power press
  toggles Pocket Mode; a 1.5-second hold invokes the configured system power
  action. L/R and volume adjustment remain active while pocketed; inward
  rocker mute/unmute is ignored. Select hold-to-Home and its progress overlay
  are disabled and reset while pocketed. A hold already in progress is
  cancelled on entry, and a fresh Select press is required after waking the
  display. The Pocket Mode hints show L/R track navigation and the physical
  switch action to wake the screen. While locked,
  button input and pending gestures are discarded; face buttons, D-pad, START,
  and SELECT otherwise remain ignored without waking the screen. Waking restores
  the parent-limited brightness and restarts the inactivity timer. Outside
  music, normal system power handling is unchanged.

## Movie and TV playback

- A toggles pause/resume. D-pad left/right seeks by ten seconds; holding either
  repeats the seek.
- Y cycles Fit, Stretch, and Crop presentation. TV playback uses L/R to move
  to the previous/next episode; movies do not assign L/R to playback.
- Hold Select for two seconds to exit to Home. The shared progress card appears
  after its 300 ms activation delay and cancels immediately on release. Movie
  watch-later position and TV episode progress keep their existing resume data.
- B has no playback action. It remains Back during menu navigation.

## System menu

The current frontend provides a system menu with a shutdown option
and a confirmation step before powering off the device.

## Scope and limitations

The Kid Mode overlay disables RetroArch's configuration menu and state hotkeys.
The Parent Center and X progress action are inaccessible to children outside
the PIN-gated parent flow. The hardware service continues to own brightness,
audio, mute, and the Home hold.

The installed firmware has readable candidate cores for all seven supported
Phase 3 platform groups. Physical button mapping, stretch, save-state behavior,
and game compatibility for the newly enabled cores remain pending owner review.
The power key uses its normal logind handling outside the active music player;
music-only interception is documented above and awaits physical acceptance.
