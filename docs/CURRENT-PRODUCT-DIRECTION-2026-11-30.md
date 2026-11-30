# Retro KiddOS — Current Product Direction
_Last updated: November 30, 2026_

This document is the current source of truth for the product experience and development priorities. It supersedes older descriptions where they conflict.

## 1. Product mission

"Every hour we spend developing should make it easier for you and your kids to play games together..."

Retro KiddOS is a deliberately simple, family-oriented experience for FunnyPlaying Retro Pixel Pocket handhelds. The child-facing interface should require minimal reading, navigation, and adult assistance.

Avoid recreating the complexity of EmulationStation. Prefer direct access, fixed defaults, clear artwork, and predictable controls.

## 2. Home screen evolution

The interface evolved through three stages:

1. **Games-only:** Home displayed four game slots in a 2x2 grid. Selecting a game launched it.
2. **Media categories:** Home displayed Games, Music, Movies, and TV Shows. Each category opened its own 2x2 content grid.
3. **Current design — four featured items:** Home displays four directly assigned items in a 2x2 grid:
   - One featured game
   - One featured movie
   - One featured music playlist
   - One featured TV show season

The current design is Stage 3. Do not reintroduce category browsing or multiple content slots per category without an explicit product decision.

Selecting a featured item should launch or play it directly. Home is not a general-purpose media browser.

## 3. Parent Center

Parent Center is the adult-facing management interface, not part of child-facing navigation.

Parents use the existing library discovery and assignment mechanisms to select the four Home features. Each category has one featured assignment.

| Home feature | Assignment |
|---|---|
| Game | One game |
| Movie | One movie |
| Music | One playlist |
| TV | One show season |

The Parent Center UI, data model, and assignment/clearing operations must agree with this one-assignment-per-category model.

Do not assume that hardcoding slot index zero is a bug: it may be correct for the current model. Conversely, do not leave a four-slot selection UI in place if only one assignment is supported. Make the UI and model consistent.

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

## 5. Multiplayer

Multiplayer is a separate experience, not a fifth Home tile or a media category.

- R opens the Multiplayer page.
- L returns to Home.
- The Multiplayer page contains a curated collection of games that support multiplayer across handhelds.
- It must not simply expose every installed game.
- Devices should present a consistent curated game list so players can find and join the same games.

The Multiplayer page, discovery/connection flow, and child-friendly join experience still require implementation.

### Networking status

Two-handheld direct peer-to-peer networking has been demonstrated:

- Blue hosted and Purple joined.
- Both devices retained normal home Wi-Fi/SSH through `wlan0`.
- The dedicated `p2p0` link carried direct traffic.
- Direct-link ping averaged approximately 23 ms.
- Sailor Moon (FBNeo) successfully connected through RetroArch netplay and gameplay felt good.

This proves a working two-device networking path and a two-player game test. It does **not** prove automated KiddOS discovery, pairing, joining, or three-player gameplay.

### Christmas 2026 multiplayer goal

Three-player arcade multiplayer is a required goal for Christmas 2026:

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

The intended library includes:

- Game Boy
- Game Boy Color
- Game Boy Advance
- Arcade
- Super Nintendo
- Sega Genesis / Master System
- Nintendo Entertainment System

The exact initial game set may vary by device and child. The interface should hide unnecessary platform and system complexity.

## 8. UX principles

1. Minimize reading and adult assistance.
2. Prefer direct launch/play over intermediate browsing.
3. Keep the child-facing Home screen to four featured items.
4. Use clear artwork and a consistent visual language.
5. Keep parent configuration separate from child navigation.
6. Make multiplayer easy to discover and join.
7. Avoid exposing technical settings and library complexity to children.

## 9. Implementation review checklist

When reviewing changes, verify:

- Home renders exactly four featured items, one per media category.
- Each Home item launches or plays directly.
- Parent Center assigns and clears the correct single item for each category.
- Parent Center does not show misleading multi-slot controls.
- TV season assignments launch only the selected season.
- Multiplayer is accessible with R and returns Home with L.
- The multiplayer list is curated and consistent across devices.
- Networking uses the proven direct P2P path rather than relying on router Wi-Fi for gameplay.
- Two-device and three-device test results are documented separately.
- Blue remains the primary development and fallback device until cloning is appropriate.

## 10. Status language

Distinguish clearly between:

- **Implemented:** present in code.
- **Built:** compiled successfully.
- **Deployed:** installed on a device.
- **Tested:** exercised on actual hardware.
- **Verified:** repeatably demonstrated against the intended acceptance criteria.

A feature being implemented or built does not mean it has been verified on hardware.
