# KiddOS Phase 3 handoff

## Baseline and scope

- Worktree: `KiddOS-release-christmas-2026`
- Branch: `release/christmas-2026`
- Accepted Phase 2 baseline: `f867e131041bcff2cec4569f213125fd5609781a`
- Phase 3 implementation commit: `624e2c17588b680b728e55d84a5cc188f827d747`. This local commit is based on the accepted baseline. No merge, push, tag, or release publication was performed.
- Blue is the only development/deployment device. Purple and Green were not accessed.
- Multiplayer and additional out-of-scope systems remain excluded. No ROMs were downloaded.

## Phase 3 package status

| Package | Implementation status | Verification and limits |
|---|---|---|
| 3A — additional systems | Implemented and deployed. Catalog discovery requires artwork and an installed readable core. Blue has readable AArch64 Gambatte, mGBA, FCEUmm, Snes9x, Genesis Plus GX, Beetle NeoPop, and FBNeo cores. Platform folders disambiguate ZIP/BIN extensions. Kid Mode uses the square 720×720 profile and disables RetroArch menus/state hotkeys; non-GB systems reuse its safety overlay. | Catalog/core selection and input-isolation regressions pass. New-core gameplay, physical mappings, stretch, per-core saves, and arcade set/BIOS compatibility need owner evaluation. Core presence does not prove game compatibility. |
| 3B — Direct Play / Choose & Play | Implemented and deployed. The four Home categories independently support Direct Play or ordered Choose & Play collections. Four-item pages, edge paging, incomplete final pages, retained selections, legacy assignment migration, and minimum Parent Center controls are included. | Collection, catalog migration, and Parent Center tests pass. Physical navigation and artwork presentation remain pending. |
| 3C — music player | Implemented and deployed. Now Playing has cached artwork/text, metadata, progress/timing, track count, play state, tap/hold seek, track list, per-playlist resume bookmarks, and parent shuffle/repeat settings. Returning Home stops playback. | Music workflow/controller/gesture tests pass. Blue remains muted and no playback was started for this deployment. Physical audio behavior remains pending. |
| 3D — TV seasons | Implemented and deployed. Season folders are separate assignable items with season-local ordered episodes and resume identity; legacy show-root episode folders remain playable. The existing video engine and controls were retained. | Catalog/playback workflow regressions pass. Multi-season physical playback and final-episode behavior remain pending. |
| 3E — per-game progress | Implemented and deployed. Parent Center offers Resume, Fresh Start, and confirmed Reset Progress. ROM/core/state fingerprints guard automatic state reuse; unverified states are preserved and ignored. Reset targets only that game's RetroArch state and metadata, not native `.srm` saves. Kid Mode disables manual state hotkeys and enables RetroArch's SRAM overwrite guard. | Store regression covers defaults, persistence, fresh start, state/core/ROM mismatch, corruption, targeted reset, and native-save preservation. Actual auto-state load/save behavior still needs validation per core; it is not claimed as physically verified. |
| 3F — assistance manager | Implemented and deployed for six exact-matched raw GB/GBC ROM revisions present on Blue. Parent game settings provide a global Easy Mode switch (default Off), per-game selections, Recommended/All/Enabled filters, and scrolling. The selected data is converted to RetroArch game-specific `.cht` state and auto-applied at launch only for Gambatte when Easy Mode is on. Data and CC BY-SA attribution/license are included. | Catalog identities match official No-Intro MD5 metadata and corresponding libretro cheat files from one pinned database revision. Store, UI/navigation, and input-isolation regressions pass. Cheat effects, Gambatte application, and save-state interaction still require owner evaluation. Blue's installed Sailor Moon arcade set has no matching entry in the official FBNeo `.cht` directory; it and other raw ROM revisions remain unsupported. No compatibility is claimed for other cores. |
| 3G — music pocket mode | Deferred after a bounded read-only Blue inspection. `rk8xx_pwrkey` is owned by logind (`HandlePowerKey=suspend`); `systemd-inhibit` is present but not integrated. The DSI backlight exposes brightness 0–99 and DPMS is On. Existing music auto-dimming writes brightness 1 and restores the saved setting, but it does not establish a fully-off display. The hardware service wakes that dimmed screen on ordinary gamepad activity. | Short/long power-key interception, ignored-versus-wake inputs, full panel-off behavior, and measurable power savings were not validated. No key, power, kernel, driver, or system configuration was changed and no playback was started. Existing automatic dimming remains. |

## Build, regression, and Blue deployment

- Host CMake build: passed at `/tmp/kiddos-phase3-host`.
- ARM64 build: passed; ELF is AArch64 and links the expected SDL2 libraries.
- Latest local ARM64 executable SHA-256: `c100b9ee8751599b577174573720721fc411a4c2667edf6deab560354798f2dc`. This build includes a test-only catalog-injection seam for assistance-store coverage; the production constructor retains the same six exact-match entries and launch-core restrictions.
- Focused frontend regressions passed: architecture/input, catalog refresh, collection grid, double chord, library data/migrations, media gamepad/workflow, MPV output/pause, music browser/player/seek/workflow, navigation, Parent Center, PIN, game progress store, and game assistance store.
- Shared control/audio regressions passed. Hardware-service brightness, volume, and music-timeout tests passed. RetroArch input/profile and release-builder safety regressions passed. Incremental-deploy checksum/planning tests passed.
- No full firmware image was built. No ROM/media playback, reboot, flash, or storage operation was performed.

Before deployment Blue had UI checksum `ca1a9980f0e048298c842699a28ccaac635478c0847977f51ea3bde5ad22a220`; KiddOS UI, hardware service, ConnMan, and SSH were active; `/storage/roms` was exFAT read-write with about 20 GiB free; audio was muted at volume 35/max 40; and no MPV/RetroArch process was running.

Incremental deployment first installed the UI, GB/GBC profiles, six `.cht` files, attribution, and license: 11 files, 578,827 bytes in 23 chunks, 17 unchanged managed files. A follow-up profile-only deployment disabled all RetroArch cheat hotkey variants: two files, 4,370 bytes, 26 unchanged managed files. Both deployments verified staged and installed checksums and retained rollback metadata. The deployed UI checksum remains:

`08b31e752dfaba23734a4f29543fa0719dc0a4aca08524eb98054905eb5946e0`

This remains the deployed binary because the later local build only changes assistance-store testability and equivalent default-catalog dispatch; no user-visible runtime change warranted another Blue deployment.

Rollback executable retained on Blue:

`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-133606-66815`

After deployment, KiddOS UI, hardware service, ConnMan, and SSH were active; UI restart count was zero; all six cheat files were present; `/storage/roms` remained exFAT read-write with about 20 GiB free; audio remained muted; and no MPV/RetroArch process was running. A later passive check reconfirmed the deployed checksum, those four services active, audio muted at 35/40, about 20 GiB free, no MPV/RetroArch process, and no recent storage I/O error. No relevant UI log error or storage I/O error was found. The pre-deploy system snapshot also showed failures in the two Phase 2 TV acceptance transient units and `lastgame.service`; these unrelated services were recorded but not investigated.

## Physical owner acceptance

Automated and passive device evidence is not physical acceptance. Blue was left in normal KiddOS Home with audio muted. The owner can evaluate the deployed experience in one consolidated pass:

1. Check each Home category in both modes, including next/previous page edges, a short final page, artwork, and selection retention after playback.
2. Review music artwork/readability, play/pause, track taps versus held seeking, track list, resume position, shuffle/repeat, hardware controls, and Home stop behavior.
3. Review multiple TV seasons, episode ordering, season-local resume, L/R controls, and Home return after the final episode.
4. In parent game settings, confirm Easy Mode defaults Off; choose a verified GB/GBC game, review Recommended/All/Enabled filters, toggle selections, launch with Easy Mode on, and verify the intended assistance. Turn Easy Mode off and confirm selections persist. Check that RetroArch cheat/configuration controls remain inaccessible during play.
5. Review each supported game group for launch, 720×720 stretch, controller layout, hardware controls, menu isolation, native saves, Resume/Fresh Start, and targeted Reset Progress. Unmatched games should show no verified assistance data.

Please return consolidated feedback; routine button-by-button coordination is not needed. New-core and per-core savestate acceptance remains open until exercised on Blue.

## Outstanding Christmas release gates

Phase 3 does not close these Phase 2/release gates:

- Full-length movie endurance.
- Unaltered full-episode TV endurance.
- Final firmware image build and physical boot.
- First-boot provisioning and unique device identities.
- Wireless fallback and reboot validation.
- Cold-boot audio persistence.
- Three-device provisioning and acceptance.
- Final storage-integrity and release regression checks.

## Restrictions and rollback

Continue to use Blue only. Do not build a full image, reboot, flash, format, alter partitions/filesystems, modify kernel/wireless drivers, change network/router settings, or touch Purple/Green. Preserve recovery images, backups, investigation evidence, and the original development worktree. Keep playback muted during unattended work. Do not commit unless requested, and do not merge, push, tag, or publish without authorization.
