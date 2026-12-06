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

The Select + Start shortcut is configured as the game-exit combination.
It was tested with the current RetroArch configuration and tested games.

The Parent Center is opened through the PIN-protected system menu. In the
parent game library, X opens the selected game's progress settings. A parent
can choose Resume, Fresh Start, or Reset Resume Point. Reset requires a second
confirmation and removes only that game's RetroArch automatic resume state and
its validation metadata. Other state files and all native saves are kept.
Unverified or mismatched automatic states are preserved and ignored until the
parent resets that resume point.

## Dedicated music player

- Now Playing: A plays/pauses; B has no action; X toggles shuffle; Y toggles
  playlist repeat; START opens Track Selection. The D-pad does not seek.
- Now Playing and Track Selection: L/R select the previous/next playing track.
- Track Selection is a vertical artwork list. Up/Down navigates; A selects and
  starts that track from the beginning; B returns to Now Playing without
  changing the track. Playback continues while the list is open.
- The Home rocker inward hold and the deliberate legacy exit chord stop music
  and return Home. B does not exit Now Playing.
- Hardware volume, mute, brightness, and Home controls remain owned by KiddOS.
- Shuffle is off and whole-playlist repeat is on by default; each playlist
  remembers its own settings in KiddOS music state. Existing global music
  options seed a playlist that has no saved player preferences. Repeat off
  returns Home when the playlist ends.
- During an active music session, a brief power-switch press toggles Pocket
  Mode. It uses the backlight power control while playback continues. L/R,
  volume, mute, and the Home rocker remain active; face buttons and D-pad are
  ignored and do not wake the display. A 1.5-second hold invokes the observed
  logind suspend action. Outside music, normal logind power handling is
  unchanged. Physical Pocket Mode acceptance remains pending.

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
