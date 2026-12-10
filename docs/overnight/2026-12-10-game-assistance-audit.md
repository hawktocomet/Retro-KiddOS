# KiddOS Game Assistance audit — December 10, 2026

## Matching and safety

Game Assistance uses a pinned catalog of raw-ROM MD5 values, the registered
platform (`gb` or `gbc`), and the expected Gambatte core filename. It does not
match by title or ROM filename alone. Matching includes the catalog's named
region/revision and exact ROM bytes. Enabled selections are stored per game;
the launch path writes a per-game autoload cheat file and applies the selected
state after loading when Easy Mode is enabled.

## Current catalog coverage

The ten supported ROM directory entries resolve to nine core platform IDs
(Genesis and Mega Drive are aliases). The shipped catalog has six verified
entries: four Game Boy revisions and two Game Boy Color revisions. No bundled
catalog entry currently covers GBA, NES, SNES, Genesis/Mega Drive, Neo Geo
Pocket, Neo Geo Pocket Color, or Arcade. Those screens correctly report that
no verified assistance is available.

Bubble Bobble currently has no matching entry. The local test ROM's MD5 is
`11c49d405eef2174d9c14682204bb458`; it does not match any of the six catalog
hashes. The ROM remains private and is not copied into this audit or Git.
Adding title-based fallback or guessed codes would weaken revision safety, so
the empty result is intentional until a verified matching database record is
available.

## Verification and limits

`run-game-assistance-store-tests.sh` passes. It checks exact hash/core matching,
parsing all six bundled `.cht` files, per-game persistence, recommended filters,
and generation of enabled and disabled autoload files. This is automated store
and launch-configuration coverage; it does not prove a cheat's in-game effect
on Blue. No code was added for unsupported games, and no cheat activation is
claimed as physically verified in this iteration.
