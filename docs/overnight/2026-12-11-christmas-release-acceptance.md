# Christmas release physical acceptance plan

**Status:** Game Assistance has been physically accepted on Blue; remaining
physical release checks below are still outstanding. Automated evidence does
not substitute for those checks.

## Physical tests still required

1. **Platform coverage:** representative short gameplay and controls on GB,
   GBC, GBA, NES, SNES, Genesis/Mega Drive, NGP, NGPC, and horizontal Arcade;
   include the existing Save/Resume and Select-hold behavior without repeating
   previously accepted checks unless a regression appears.
2. **Vertical Arcade:** launch a verified vertical set and confirm orientation,
   Fit/Stretch, bezel viewport, controls, and safe return to Home.
3. **Media endurance:** complete one full-length movie and one unaltered full
   TV episode through KiddOS, confirming audio, resume/progress, and no thermal,
   decoder, or storage failure.
4. **Cold boot and persistence:** perform normal shutdown and cold boot; check
   Home, saved audio/brightness/theme/Wi-Fi preferences, game progress and
   media checkpoints, storage mount/health, and safe shutdown.
5. **Wireless:** confirm normal Wi-Fi reconnect after cold boot. Gameplay-time
   wireless drops correlated with display teardown remain a known hardware
   issue; the permanent kernel-level correction is deferred.
6. **Independent device qualification:** prepare and qualify Blue and Purple
   separately with their own selected content, settings, credentials, saves,
   and progress. Do not treat Blue's test library or one device's acceptance
   as proof for Purple.

## Accepted Game Assistance checks

The owner reports that all seven Game Assistance physical acceptance checks
passed on Blue with runtime generation `20261211-074459-168472`. This accepts
the three-level Master Easy Mode, per-game assistance, and individual-cheat
controls. Bubble Bobble remains outside the installed cheat-data set and was
not part of this coverage claim; see the [coverage audit](2026-12-10-game-assistance-audit.md).

## Already accepted; keep closed absent a regression

The owner accepted Home navigation and shared styling, platform badges,
theme-adaptive bezels, box art, RetroArch hotkey corrections, Fit/Stretch and
bezel behavior, the two-second Select hold exit, Music, Pocket Mode (including
the Select-hold exception), Movie, and TV playback. Music Pocket Mode passed
all eight checks; Blue's 50-game box art passed. Game Assistance is also
accepted as recorded above. These checks are separate from the remaining
platform and endurance qualification.

## Evidence boundary

The target-side Game Assistance probes, software regression tests, ARM64 build,
hash checks, and passive service/storage health checks are automated evidence.
They are not physical acceptance. Record only consolidated owner-reported
results as physical pass/fail.
