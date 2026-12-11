# Christmas release stabilization — December 11, 2026

**Scope:** Blue host/device audit only. No image build, SD-card write, reboot,
kernel/DTB/GPIO/wireless-driver change, or Purple/Green operation was done.
The current product direction is two stable, fully populated devices—Blue and
Purple—with Green reserved as the post-Christmas development console.

## Current release gate update — December 11, 2026

The owner accepts Game Assistance as feature-complete at the current Christmas
catalog coverage. Blue runs authorized runtime generation
`20261211-130553-181558`; exact matches and selected-code activation files
were verified on the target. New in-game cheat effects were not physically
tested. NGP has no usable upstream code values, and FBNeo Arcade remains
unsupported pending exact set/revision matching and activation validation.
Further database expansion is deferred. The current decision and remaining
physical gates are in the
[`Christmas acceptance plan`](2026-12-11-christmas-release-acceptance.md) and
[`catalog report`](2026-12-11-game-assistance-catalog-expansion.md).

Blue is a development/test device, not independently qualified as a final
Christmas card. Purple has not been modified or qualified. Both devices still
need owner-selected content and settings, safe preparation from an accepted
OS/runtime baseline, and independent physical qualification. The original
Christmas image noted below predates accepted UI/runtime work; final card
preparation must use a current accepted package and an authorized production
write workflow.

## Subsequent physical acceptance — December 11, 2026

The owner reports that all seven Game Assistance physical checks passed on
Blue at generation `20261211-074459-168472`. This accepts the three-level
Master Easy Mode, per-game assistance, and individual-cheat implementation.
Blue's accepted UI hash is
`ba9b1d29cb1426791610ea4cc1ac5c08dce8720f053d5c00dbed208ee36a204b`.
This acceptance does not claim Bubble Bobble data is installed; the source
contains its authentic exact-match CHT, but the target data omission and
broader database coverage remain open. The investigation and proposed
integrity-preserving expansion are in
[`2026-12-10-game-assistance-audit.md`](2026-12-10-game-assistance-audit.md).
The earlier target-probe notes below are the pre-acceptance snapshot.

## Game Assistance investigation — pre-expansion snapshot

The counts and device state in this section are historical and superseded by
the current release-gate update above and the
[catalog expansion report](2026-12-11-game-assistance-catalog-expansion.md).

Blue's 50-game catalog has two exact installed database anchors with matching
GB/GBC cheat files:

| Game | Platform/core | ROM MD5 | Parent Center list | Physical test choice |
|---|---|---|---:|---|
| Kirby's Dream Land | GB / Gambatte | `a66e4918edcd042ec171a57fe3ce36c3` | 33 total, 5 Recommended | Infinite lives (`FA6-DBB-4C1`) |
| Game & Watch Gallery 3 | GBC / Gambatte | `f1bb0127347994b46258adbda0dc0b16` | 10 total, 1 Recommended | Unlimited Lives/Misses (`010082C1`) |

The installed core is `/storage/cores/gambatte_libretro.so`, SHA-256
`e4f709c6cfbdfce7f3d5cef0896828a89a663ab3741fd4fb95af2b44957a27ff`.
Six of the seven authentic source CHT files are installed on Blue. Bubble
Bobble's exact-match CHT is in source and the packager, but absent on Blue; the
current runtime integrity whitelist cannot authorize an isolated CHT update.
The other 47 test ROMs have no exact catalog match and must remain unavailable.

The owner's physical report that no games offer assistance has not been
reproduced by the target-side Parent Center probes. The actual controller path
returned the lists above for Kirby and Game & Watch Gallery 3. A separate
temporary-config launch probe generated the two exact Gambatte autoload files
and enabled codes only when Easy Mode and a per-game selection were both on.
Blue currently has Easy Mode **Off** and no saved game selections. That
explains why no cheat effect is applied by default; it does not explain the
reported empty Parent Center lists. The automated probes did not capture the
installed screen or launch a game, so the discrepancy and live effects remain
unresolved pending owner physical acceptance. No cheat code was invented,
matching was not relaxed, and Blue's settings were not changed.

Tomorrow's Game Assistance test: enable Easy Mode temporarily, open each exact
title in Parent Mode → Games, enable the named Recommended code, launch the
same ROM, and confirm the effect. Return Easy Mode to its prior value. If the
list is still empty, record the exact game and screen shown. The complete
evidence and data limits are in
[`2026-12-10-game-assistance-audit.md`](2026-12-10-game-assistance-audit.md).

## Software audit and test coverage

The implementation and current tests cover Home/category navigation, Direct
Play and Choose & Play assignment, catalog refresh and empty discovery,
Parent Center/PIN flows, all registered platform/core launch mappings,
RetroArch hotkey sanitization, orientation-aware data-driven bezels,
Fit/Stretch and independent profile persistence, contextual controls, the
Select-hold timing/cancel/reset policy and Pocket Mode exception, game
save/resume identity, movie watch-later and TV progress paths, music
playlist/session state, audio output caps/mute, brightness policy, themes,
artwork aspect ratios, runtime update integrity/recovery/rollback, storage and
boot provisioning checks.

No additional software regression was demonstrated. Physical play on each
core, full-length media endurance, cold boot and device-to-device provisioning
remain physical gates, not automated assertions.

Validation completed:

- All 37 `device/working-ui/tests/run-*.sh` runners passed. The Select-hold
renderer emitted 96 actual 720×720 frames across all eight themes.
- Five additional working-UI deployment/content tests passed: Blue deployment
  scope, incremental deployment plan, Home-header contract, GB bezel
  deployment contract, and a host MPV watch-later integration test.
- All 12 Python and 3 shell tests in `tools/release-image/tests/` passed.
- Hardware service `make test` passed all six policy/store tests; the shared
  audio/control suite passed, including mute/output safety and Pocket Mode.
- The target-side Game Assistance Parent Center and launch-preparation probes
  passed for the two exact anchors. They do not prove in-game effects.
- Cross-compiled the current KiddOS UI for AArch64 with `-Wall -Wextra -Werror`.
  Build SHA-256 is `c659792c7f9bc4725e67fdcd16a0a5dff3a6729f95038ef4aab01a5886ebea41`,
  identical to the existing Build-Workspace artifact and Blue's installed UI.
- `git diff --check` passed. No ROM, movie, music, TV episode, private network
  credential, or test media was added to the intended source change set.
- A scripted MPV option comparison could not authenticate through the SSH
  alias in noninteractive mode. The later read-only interactive SSH check
  confirmed the same Blue MPV binary and 1,049 lines from its option table;
  the compiled KiddOS binary is unchanged from the accepted target build, so
  no MPV argument change was introduced here.

## Blue deployment and device state

There was no new deployment because the rebuilt executable hash is unchanged
and no safe runtime correction was found that required deployment. Blue
remains on accepted generation `20261210-222526-150403`, with UI SHA-256
`c659792c7f9bc4725e67fdcd16a0a5dff3a6729f95038ef4aab01a5886ebea41` and MPV
SHA-256 `eeb13262068bed5552abbfcf0279e3c3ed19c16e654966701b53b10c9dc6713a`.

Read-only post-audit checks: KiddOS Home, runtime integrity, hardware service,
ConnMan and SSH were active; `/storage` and `/storage/roms` were mounted; free
space was about 234 MiB on STORAGE and 4.0 GiB on GAMES; no RetroArch or MPV
playback process was active. Blue remained at normal idle Home. Existing
runtime rollback snapshots, content, settings and saved progress were left
untouched. Purple and Green were not accessed. Host free space is 36 GiB.

The current generation and executable hash are the deployment checkpoint;
there is no new rollback generation for this audit. Do not roll back or
redeploy an unchanged binary.

## Christmas SD-card workflow

[`CHRISTMAS-SD-PROVISIONING.md`](../CHRISTMAS-SD-PROVISIONING.md) documents
separate card backups, target identity checks, verified writes/readback,
per-device content manifests, the GAMES layout/art conventions, preference
and progress isolation, safe unmounting, final checks, and recovery. It does
not choose media or write a card.

The preserved Dec 9 image is content-free but predates the latest accepted UI
and assets; it is not a final card image. The current guarded flash utility is
test-card-specific. Do not flash the older image or misuse that test utility
for final cards. Freeze the approved runtime package and use a production-safe
writer/card workflow when the owner selects the final content and card plan.

## Physical acceptance still required

See the concise owner checklist in
[`2026-12-11-christmas-release-acceptance.md`](2026-12-11-christmas-release-acceptance.md):
representative gameplay on every supported platform, vertical Arcade,
full-length movie and TV endurance, cold boot, audio/preference persistence,
normal Wi-Fi reconnect, and independent Blue and Purple qualification.
Game Assistance coverage is accepted as described above. Its automated
matching/activation checks are not physical proof of in-game effects. The
previously accepted interface, media behavior, gameplay display, hold-to-exit,
art, badges, and bezel appearance stay closed unless the owner reports a
regression.

## Deferred after Christmas

Media Manager development; independent reproducible factory-image work; OS
footprint reduction; compact provisioning improvements; ZyperOS/plastron
architecture research; kernel/DTB/driver modernization and permanent wireless
power management; multiplayer; additional platforms. Green is the dedicated
development console after release stabilization.

## Source-control record

At the initial overnight handoff, the source baseline was
`b728b3f15fefdfd5f448ab7d2cc7cadf60a194c0` and no push, merge, tag, or release
publication had been done. Subsequent to owner acceptance, the three-level
Game Assistance implementation, tests, and handoff updates were committed as
`a54ab0c244fb0b73ac9f1a14903a4298592dcb95`. That commit and the five
accumulated accepted commits were pushed to the current origin branch. Blue's
accepted runtime generation and binary hash are recorded above; no image build
or SD-card write was performed.
