# Christmas release physical acceptance plan

**Status:** owner evaluation outstanding; no physical checks are inferred from
host tests or passive device diagnostics.

## Physical tests still required

1. **Game Assistance:** turn Easy Mode on for testing. In Parent Mode → Games,
   select Kirby's Dream Land (GB) and enable **Infinite lives**; then select
   Game & Watch Gallery 3 (GBC) and enable **Unlimited Lives/Misses**. Confirm
   both entries appear, persist, and affect live gameplay. Restore Easy Mode to
   its original value after the test. Record the screen/title if either list is
   empty. These are the only exact installed GB/GBC test-library matches with
   cheat data on Blue. Bubble Bobble's CHT is missing on Blue under the current
   integrity update policy.
2. **Platform coverage:** representative short gameplay and controls on GB,
   GBC, GBA, NES, SNES, Genesis/Mega Drive, NGP, NGPC, and horizontal Arcade;
   include the existing Save/Resume and Select-hold behavior without repeating
   previously accepted checks unless a regression appears.
3. **Vertical Arcade:** launch a verified vertical set and confirm orientation,
   Fit/Stretch, bezel viewport, controls, and safe return to Home.
4. **Media endurance:** complete one full-length movie and one unaltered full
   TV episode through KiddOS, confirming audio, resume/progress, and no thermal,
   decoder, or storage failure.
5. **Cold boot and persistence:** perform normal shutdown and cold boot; check
   Home, saved audio/brightness/theme/Wi-Fi preferences, game progress and
   media checkpoints, storage mount/health, and safe shutdown.
6. **Wireless:** confirm normal Wi-Fi reconnect after cold boot. Gameplay-time
   wireless drops correlated with display teardown remain a known hardware
   issue; the permanent kernel-level correction is deferred.
7. **Independent device qualification:** prepare and qualify Blue and Purple
   separately with their own selected content, settings, credentials, saves,
   and progress. Do not treat Blue's test library or one device's acceptance
   as proof for Purple.

## Already accepted; keep closed absent a regression

The owner accepted Home navigation and shared styling, platform badges,
theme-adaptive bezels, box art, RetroArch hotkey corrections, Fit/Stretch and
bezel behavior, the two-second Select hold exit, Music, Pocket Mode (including
the Select-hold exception), Movie, and TV playback. Music Pocket Mode passed
all eight checks; Blue's 50-game box art passed. These are separate from the
remaining platform and endurance qualification above.

## Evidence boundary

The target-side Game Assistance probes, software regression tests, ARM64 build,
hash checks, and passive service/storage health checks are automated evidence.
They are not physical acceptance. Record only consolidated owner-reported
results as physical pass/fail.
