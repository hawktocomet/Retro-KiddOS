# Game Assistance — Blue Audit and Physical Test Plan

**Updated:** December 11, 2026
**Device:** Blue
**State:** target discovery and launch-file generation verified; in-game effects
and the owner's reported empty-screen behavior still need physical retest.

## Exact GB/GBC acceptance anchors

Blue's 50-game test collection contains two exact catalog matches that are
ready for physical testing:

| Installed title | Platform/core | ROM MD5 | Installed cheat file | Available target choices |
|---|---|---|---|---:|
| Kirby's Dream Land | GB / Gambatte | `a66e4918edcd042ec171a57fe3ce36c3` | `Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht` | 33; 5 Recommended |
| Game & Watch Gallery 3 | GBC / Gambatte | `f1bb0127347994b46258adbda0dc0b16` | `Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht` | 10; 1 Recommended |

The physical test choices are **Infinite lives** in Kirby's Dream Land and
**Unlimited Lives/Misses** in Game & Watch Gallery 3. Those names, codes and
ROM matches are taken from the pinned libretro database revision in
`device/working-ui/cheat-data/NOTICE.md`; no codes were inferred or generated.

Bubble Bobble is also an exact GB ROM match (MD5
`11c49d405eef2174d9c14682204bb458`), but its `.cht` file is missing on Blue.
The other 47 installed test ROMs do not match the current exact-hash catalog.
They correctly remain unavailable. The source contains five GB and two GBC
catalog records; only Kirby and Game & Watch Gallery 3 have both matching ROMs
and cheat files currently installed on Blue.

## End-to-end results on Blue

Read-only inspection found:

- RetroArch 1.20.0 and the installed `/storage/cores/gambatte_libretro.so`
  (SHA-256 `e4f709c6cfbdfce7f3d5cef0896828a89a663ab3741fd4fb95af2b44957a27ff`).
- Both accepted anchors map to platform IDs `gb` / `gbc`, core library name
  `Gambatte`, and core file `gambatte_libretro.so`.
- Six of the seven source cheat files are installed. The Kirby cheat file's
  SHA-256 is `ae818bd5b925cbe26f95908a2f274fc8e8fc157715a2a89b81f837051a1862e7`;
  the Game & Watch Gallery 3 file's SHA-256 is
  `d0b7d4bfd1f8298f44cbb7efd67303ea49fb7f0c05f1b1025856991e5e141198`.
- A temporary ARM64 probe ran the current `GameAssistanceStore` against Blue's
  real files. A second probe exercised the actual `ParentCenterController`
  selection and `openGameAssistance()` path. It reported 5 Recommended choices
  for Kirby and 1 for Game & Watch Gallery 3.
- With a temporary configuration root under `/tmp`, the launch preparation
  path wrote selected cheats to
  `<config>/autoload/<game-id>/Gambatte/<ROM stem>.cht` and set
  `applyAfterLoad=1` for both anchors. The files and temporary configuration
  were removed afterward. No persistent preferences, saves, content, or active
  gameplay were changed.
- The production setting on Blue remains `easy-mode.conf = OFF`; there are no
  per-game selection files. This is the direct reason no cheat is currently
  selected for launch. Parent Mode keeps the list available while Easy Mode is
  off, and saves per-game choices independently; launch disables all codes
  until Master Easy Mode is on.
- The RetroArch base configuration points to the stock cheat directory. For a
  matched KiddOS launch, the generated profile replaces the managed base values
  with the game-specific autoload directory and enables auto-apply only when
  Easy Mode and a saved selection are both on. Existing profile tests cover
  duplicate-key removal and active/inactive generated configurations.

The owner's report that no choices appeared in any game was **not reproduced**
by the target-side store or Parent Center controller probes. Those probes do
not capture the installed screen, and they do not replace the owner's physical
observation. The next physical test should use the two exact titles above. If
either still displays “NO VERIFIED CHEATS,” record the selected title and
screen; that would indicate a mismatch between the running UI path and the
target-tested controller path.

## Bubble Bobble packaging omission

The source and factory packager include Bubble Bobble's authentic seventh
`.cht` file. I did not extend the legacy direct file-transfer helper: that
helper is outside the installed authorized-runtime whitelist and would not
provide the persistent integrity authorization required for a safe target data
update. The supported runtime manifest currently accepts the UI executable
and scoped assets, not `.cht` data. The production image packager copies the
complete source cheat-data tree.

The currently installed runtime-integrity policy authorizes the UI executable
and scoped UI assets, not `.cht` data files. I did not bypass that policy or
write Bubble Bobble data directly onto Blue. Installing it on the current card
requires either a separately authorized content-data update path or the next
owner-approved image provisioning step. This omission does not block the two
available physical test anchors.

## Physical test procedure

For each anchor in Parent Mode → Games:

1. Turn Master Easy Mode **On** for this test.
2. Open the exact title's Game Settings → Configure Game Assistance.
3. Enable **Infinite lives** for Kirby or **Unlimited Lives/Misses** for Game
   & Watch Gallery 3. Confirm the selected state persists after leaving and
   reopening the page.
4. Launch the same ROM and verify the named effect in gameplay. Exit normally
   and confirm save/resume remains intact.
5. Restore Master Easy Mode to its original **Off** preference after testing
   unless the owner chooses to retain it.

The exact ROM match, available list, core compatibility, generated file,
selected flag, and auto-apply configuration are automated/target-verified. The
actual cheat effect in a live game remains pending owner physical acceptance.
Gambatte's official documentation lists RetroArch Cheats as supported and
identifies its core library name as `Gambatte`:
[Libretro Gambatte documentation](https://docs.libretro.com/library/gambatte/).
