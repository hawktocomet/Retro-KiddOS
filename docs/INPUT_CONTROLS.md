# Input Controls

This document describes the Phase 3 SDL frontend controls. New platform
profiles and per-core game behavior remain subject to consolidated physical
acceptance on Blue.

## KiddOS frontend

- D-pad: navigate the game carousel and menus.
- A: confirm the selected action.
- B: back/cancel where supported.
- Start: open the system menu.
- Select + Start: exit a running game and return to KiddOS.
- X: opens game progress settings only inside the PIN-protected Parent Center.
- In parent game settings, choose Resume, Fresh Start, confirmed Reset Progress,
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

The Select + Start shortcut is configured as the game-exit combination.
It was tested with the current RetroArch configuration and tested games.

The Parent Center is opened through the PIN-protected system menu. In the
parent game library, X opens the selected game's progress settings. A parent
can choose Resume, Fresh Start, or Reset Progress. Reset requires a second
confirmation and removes only that game's RetroArch automatic state and its
validation metadata; native `.srm` saves are kept. Unverified or mismatched
automatic states are preserved and ignored until the parent resets progress.

## Dedicated music player

- A toggles play/pause.
- A short D-pad Left/Right press selects the previous/next track. Holding either
  direction seeks backward/forward; release after seeking does not skip a
  track.
- L/R select previous/next track.
- Up/Down opens the current playlist track list; B returns to Now Playing.
- B from Now Playing stops playback, saves the selected track and position,
  and returns Home.
- Hardware volume, mute, brightness, and Home controls remain owned by KiddOS.
- Parents can enable shuffle and turn off whole-playlist repeat. Repeat-all is
  the default.
- Now Playing retains the accepted automatic dimming behavior. Pocket screen-off
  playback is not implemented.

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
The power key still uses normal system suspend outside the music player; no
music-only screen-off interception was deployed.
