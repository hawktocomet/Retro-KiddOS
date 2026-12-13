# Christmas release physical acceptance plan

**Status:** The owner accepts Game Assistance as feature-complete for Christmas
at the current database coverage. Previously accepted behavior remains closed;
the independent Blue and Purple physical release checks below are outstanding.
Automated evidence does not substitute for those checks.

## Physical tests still required

1. **Platform coverage:** representative short gameplay and controls on GB,
   GBC, GBA, NES, SNES, Genesis/Mega Drive, NGP, NGPC, and Arcade; include
   Save/Resume and Select-hold behavior without repeating accepted checks
   unless a regression appears.
2. **Media endurance:** complete one full-length movie and one unaltered full
   TV episode through KiddOS, confirming audio, resume/progress, and no thermal,
   decoder, or storage failure.
3. **Cold boot and persistence:** perform normal shutdown and cold boot; check
   Home, saved audio/brightness/theme/Wi-Fi preferences, game progress and
   media checkpoints, storage mount/health, and safe shutdown.
4. **Wireless:** confirm normal Wi-Fi reconnect after cold boot. Gameplay-time
   wireless drops correlated with display teardown remain a known hardware
   issue; the permanent kernel-level correction is deferred.
5. **Independent device qualification:** prepare and qualify Blue and Purple
   separately with their own selected content, settings, credentials, saves,
   and progress. Do not treat Blue's test library or one device's acceptance
   as proof for Purple.

## Remaining delivery preparation

1. The owner selects the final games, movies, TV shows, music/playlists,
   artwork, assignments, Parent PIN and per-device preferences. Keep Blue and
   Purple content, credentials, saves and playback progress independent.
2. Establish a current release-compatible OS/runtime package and a
   production-safe card-writing workflow. The preserved Christmas image
   predates accepted runtime work, and the existing guarded writer is
   test-card-specific; neither is a final-card path yet.
3. Back up each intended card with verified checksums, confirm capacity, stage
   its selected content under the SD-card data contract, validate ROM/media
   catalogs and artwork, and verify the copied files before safe unmounting.
4. After the owner authorizes card preparation, boot and qualify each device
   independently using the physical checklist above. Do not treat Blue's
   development card as Purple qualification.

## Current Game Assistance status

The owner accepts the current pinned catalog coverage for Christmas. The
integrity-protected catalog is deployed on Blue in generation
`20261211-130553-181558`; target matching and activation-file preparation pass.
The audited 50-game library has 25 exact usable matches. Bubble Bobble is now
included. NGP has no usable upstream codes because available records contain
only unknown `??` values. FBNeo Arcade remains unsupported because exact
archive-set/revision matching and its activation path are not validated. These
are accepted coverage limitations; further database expansion is deferred.

The three-level Master Easy Mode, per-game assistance and individual-cheat
controls were physically accepted on Blue at generation
`20261211-074459-168472`. In-game effects for newly exposed database codes have
not been physically tested. Do not record those effects as passes or represent
the automated activation-file checks as physical gameplay validation. Current
coverage and the exact candidate codes are listed in the
[catalog expansion report](2026-12-11-game-assistance-catalog-expansion.md).

## Earlier Game Assistance physical checks

The owner reports that all seven Game Assistance physical acceptance checks
passed on Blue with runtime generation `20261211-074459-168472`. This accepts
the three-level Master Easy Mode, per-game assistance, and individual-cheat
controls. At that generation Bubble Bobble was not covered. Its exact data is
included in the current pinned catalog, but its newly exposed in-game effect
has not been physically tested. See the
[catalog report](2026-12-11-game-assistance-catalog-expansion.md).

## Already accepted; keep closed absent a regression

The owner accepted Home navigation and shared styling, platform badges,
theme-adaptive bezels, box art, RetroArch hotkey corrections, Fit/Stretch and
bezel behavior, the two-second Select hold exit, Music, Pocket Mode (including
the Select-hold exception), Movie, and TV playback. Music Pocket Mode passed
all eight checks; Blue's 50-game box art passed. Game Assistance is also
accepted as recorded above. These checks are separate from the remaining
platform and endurance qualification.

The owner also physically accepted the Arcade presentation simplification on
Blue at runtime generation `20261211-163639-195078`: portrait and landscape
Fit within the horizontal bezel opening, Stretch, and saved scaling preference
restoration. Do not repeat these checks absent a regression.

## Evidence boundary

The target-side Game Assistance probes, software regression tests, ARM64 build,
hash checks, and passive service/storage health checks are automated evidence.
They are not physical acceptance. Record only consolidated owner-reported
results as physical pass/fail. Blue is the only device with this catalog
generation; Purple still needs its own approved runtime/content preparation
and qualification.
