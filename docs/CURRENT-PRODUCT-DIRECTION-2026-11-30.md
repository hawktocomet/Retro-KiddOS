# Retro KiddOS — Current Product Direction
_Updated: December 5, 2026_

This document is the current source of truth for the product experience and development priorities. It supersedes older descriptions where they conflict.

## 1. Product mission

"Every hour we spend developing should make it easier for you and your kids to play games together..."

Retro KiddOS is a deliberately simple, family-oriented experience for FunnyPlaying Retro Pixel Pocket handhelds. The child-facing interface should require minimal reading, navigation, and adult assistance.

Avoid recreating the complexity of EmulationStation. **Curate on the computer. Configure on the handheld. Play without complications.** Prefer direct access, fixed defaults, clear artwork, and predictable controls.

## 2. Home screen evolution

The interface evolved through three stages:

1. **Games-only:** Home displayed four game slots in a 2x2 grid. Selecting a game launched it.
2. **Media categories:** Home displayed Games, Music, Movies, and TV Shows. Each category opened its own 2x2 content grid.
3. **Current design — four category tiles:** Home keeps Games, Movies, Music playlists, and TV seasons in a 2x2 grid. Each category can independently use Direct Play or Choose & Play.

Direct Play uses the assigned item's artwork and launches it immediately.
Choose & Play presents every valid installed item, four items per page, using
the parent-controlled collection order. Content is curated and installed from
the future desktop Media Manager. The child has no file browser, search,
sorting, or platform filters.

Home is not a general-purpose media browser.

## 3. Parent Center

Parent Center is PIN-protected and adult-facing, not part of child-facing
navigation. Phase 4.25 simplifies category settings to Home Mode plus either
Select Item or Arrange Collection. Every valid installed item is available in
Choose & Play; the handheld has no approval, hide, bulk, or platform-filter
controls. Games also expose explicit Game Settings, Master Easy Mode, and
supported system styles. Parent Center retains per-game progress/assistance,
device restrictions, Wi-Fi, themes, and read-only Device Information.
Automated checks and Blue deployment evidence are recorded in
[PHASE4-HANDOFF.md](PHASE4-HANDOFF.md). Physical acceptance of this correction
was completed by the product owner: all nine Phase 4.25 checks passed, and the
owner reported that everything works great. The accepted baseline is commit
`7cdcd5f07b14d519ebfb556813e298798f270632`, UI SHA-256
`e207898a8e15252eae9dcdbdc7b77cbfac0d6cf092201aa29b703a06d4697f7c`.

Phase 4.5 focuses on music: track changes begin at zero while reopening a
playlist resumes its single session checkpoint; pause/resume preserves the
current position. Now Playing and Track Selection receive a music-specific
artwork-first visual treatment. B is inert in Now Playing, B in Track Selection
returns to Now Playing, and only the Home rocker hold or legacy exit chord
deliberately exits music. Control glyphs identify the physical button actions,
and title/artist text has separate bounded regions. Music Pocket Mode remains
deferred until the power-key event and actual backlight-off behavior can be
verified on Blue.

| Home category | Direct Play assignment |
|---|---|
| Game | One game |
| Movie | One movie |
| Music | One playlist |
| TV | One show season |

Choose & Play stores an ordered list per category while preserving the
independent Direct Play assignment. Changing a presentation mode or order
changes references only; it does not alter SD-card content.

## 4. TV show library contract

A TV show has shared artwork at its root and separate season folders.

Example:

    tvshows/
      TMNT/
        poster.jpg
        Season 01/
          ...
        Season 02/
          ...

Each season is independently assignable in Parent Center. Its display name should be understandable, such as "TMNT Season 1".

Selecting the featured TV item launches only the assigned season. The TV show root provides shared artwork; it is not itself the playable assignment.

## 5. Multiplayer (outside the Christmas 2026 release)

Multiplayer is a separate experience, not a fifth Home tile or a media category.

- R opens the Multiplayer page.
- L returns to Home.
- The Multiplayer page contains a curated collection of games that support multiplayer across handhelds.
- It must not simply expose every installed game.
- Devices should present a consistent curated game list so players can find and join the same games.

The Christmas 2026 release explicitly excludes multiplayer. Existing multiplayer
notes below are historical research only and do not authorize release-branch
implementation or deployment.

### Networking status

Two-handheld direct peer-to-peer networking has been demonstrated:

- Blue hosted and Purple joined.
- Both devices retained normal home Wi-Fi/SSH through `wlan0`.
- The dedicated `p2p0` link carried direct traffic.
- Direct-link ping averaged approximately 23 ms.
- Sailor Moon (FBNeo) successfully connected through RetroArch netplay and gameplay felt good.

This proves a working two-device networking path and a two-player game test. It does **not** prove automated KiddOS discovery, pairing, joining, or three-player gameplay.

### Historical Christmas 2026 multiplayer goal

The former three-player arcade goal is superseded for this personal release:

- Dada: Green
- Daughter: Blue
- Son: Purple

TMNT is the aspirational first three-player game. One-host/two-client gameplay must be tested and verified; do not describe it as complete until it has been demonstrated on three devices.

## 6. Development and device strategy

- Develop and integrate on Blue first.
- Preserve Blue's current working SD card as the development source and fallback.
- Once the Blue experience is stable, clone the card to Purple and Green.
- Do not spend current development effort on a stock-firmware installer or Green stock installation.
- Do not disturb the known-good fallback while testing changes.

## 7. Supported media and systems

The Christmas 2026 release library includes:

- Game Boy
- Game Boy Color
- Game Boy Advance
- Arcade using FinalBurn Neo
- Super Nintendo
- Sega Genesis / Mega Drive
- Nintendo Entertainment System
- Neo Geo Pocket / Neo Geo Pocket Color

Master System, PlayStation, N64, Dreamcast, PSP, Nintendo DS, and all other
additional systems are out of scope. The exact game set may vary by device and
child. The interface hides platform complexity.

## 8. UX principles

1. Minimize reading and adult assistance.
2. Prefer direct launch/play over intermediate browsing.
3. Keep the child-facing Home screen to four featured items.
4. Use clear artwork and a consistent visual language.
5. Keep parent configuration separate from child navigation.
6. Keep multiplayer out of the Christmas 2026 runtime.
7. Avoid exposing technical settings and library complexity to children.

## 9. Implementation review checklist

When reviewing changes, verify:

- Home renders exactly four category tiles.
- Each category independently supports Direct Play or Choose & Play.
- Collections page in groups of four, do not wrap between first and last pages,
  and retain selection after playback.
- Parent Center can set category modes, assign Direct Play items, and arrange
  Choose & Play collections; every valid installed item is included.
- Per-game Resume/Fresh Start settings remain parent-only. Reset requires an
  explicit confirmation and preserves native save files.
- TV season assignments launch only the selected season.
- Music playback remains dedicated to Now Playing, restores its playlist
  position, and stops when Home is reached.
- Multiplayer remains excluded from the Christmas 2026 runtime.
- Blue remains the primary development and fallback device until cloning is appropriate.

## 10. Status language

Distinguish clearly between:

- **Implemented:** present in code.
- **Built:** compiled successfully.
- **Deployed:** installed on a device.
- **Tested:** exercised on actual hardware.
- **Verified:** repeatably demonstrated against the intended acceptance criteria.

A feature being implemented or built does not mean it has been verified on hardware.
