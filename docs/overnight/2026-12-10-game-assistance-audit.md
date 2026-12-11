# Game Assistance — Blue Audit and Physical Test Plan

**Updated:** December 11, 2026
**Device:** Blue
**State:** three-level Game Assistance implementation physically accepted on
Blue, generation `20261211-074459-168472`; owner reports all seven acceptance
checks passed. This audit is a pre-expansion snapshot and is superseded for
current coverage/deployment status by the
[pinned catalog expansion report](2026-12-11-game-assistance-catalog-expansion.md).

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

The owner later reported that all seven physical acceptance checks for the
three independent controls passed on Blue at generation
`20261211-074459-168472`. This accepts the Master Easy Mode, per-game
assistance, and individual-cheat controls and their interaction. It does not
mean that Bubble Bobble was installed or physically tested; its runtime CHT
file remains absent, and broader platform coverage remains unimplemented.

## Current source coverage and expansion proposal

At the product's pinned
[libretro-database CHT tree](https://github.com/libretro/libretro-database/tree/349eee8f742f3990570f210b2f15da7614acab88/cht),
upstream has CHT directories for all nine unique database families used by
KiddOS's ten platform variants.
Directory file counts are an inventory signal only; a file is not a verified
KiddOS match until its ROM revision is joined to exact database metadata and
its core behavior is validated.

| KiddOS platform | Core family | Upstream `.cht` files at pinned revision |
|---|---|---:|
| Game Boy | Gambatte | At least 1,000 (directory listing limit) |
| Game Boy Color | Gambatte | 960 |
| Game Boy Advance | mGBA | 516 |
| NES | FCEUmm | 997 |
| SNES | Snes9x | At least 1,000 (directory listing limit) |
| Mega Drive / Genesis | Genesis Plus GX | At least 1,000 (directory listing limit) |
| Neo Geo Pocket | Beetle NeoPop | 5 |
| Neo Geo Pocket Color | Beetle NeoPop | 29 |
| Horizontal and vertical Arcade | FinalBurn Neo | 72 |

The product source currently curates seven exact GB/GBC ROM records and seven
corresponding CHT files. Six CHT files are present on Blue; the Bubble Bobble
file is the missing seventh. The source and full factory payload packager
already contain it. The old incremental deployment helper's explicit cheat
file list omitted Bubble Bobble, while the installed authorized runtime
manifest permits UI and scoped visual assets but not cheat-data files. No
direct file copy should bypass that policy.

Recommended integration, pending implementation authorization:

1. Generate a small curated catalog from one pinned libretro-database commit
   and the No-Intro metadata from that same commit. Add only entries joined by
   exact raw-ROM MD5 and the existing platform/core registry. Preserve the
   full source title/revision, CHT path, license, and source commit. Keep
   filename/title-only, hack, and alternate-revision matches unavailable.
2. Package only CHT files referenced by exact supported catalog entries,
   plus their attribution and license. Add a narrowly scoped, path- and
   SHA-256-constrained cheat-data authorization to the persistent runtime
   update policy, or supply them in a future approved full payload. Do not
   add a general writable data directory or use the legacy direct-copy helper.
3. Add tests for every catalog/data pair, exact and near-miss ROM hashes,
   platform/core mismatch, malformed CHTs, packaging hashes, and authorized
   update rejection for unlisted paths. For each newly supported core, verify
   the generated code file and apply behavior on the target before claiming
   functional support.
4. Treat FBNeo as a separate validation track. Upstream has 72 RetroArch CHT
   files; [Libretro's FBNeo documentation](https://docs.libretro.com/library/fbneo/#cheats)
   also describes a distinct native cheat package and says its options appear
   in core options rather than the RetroArch Cheats menu. Do not assume the
   cartridge ROM-MD5 contract fits zipped arcade
   sets. First establish an exact set identity and confirm the selected
   cheat mechanism with the installed core. Both Arcade orientations share
   this one core/data family.

This proposal adds coverage to the existing Parent Center and three-level
gate; it does not call for a new interface or change the accepted behavior.
No expansion data or runtime policy has been implemented in this task.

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

The exact ROM match, available list, core compatibility, generated file,
three-way enabled gate, and auto-apply configuration have automated coverage;
the owner has physically accepted all seven Game Assistance checks on Blue.
Gambatte's official documentation lists RetroArch Cheats as supported and
identifies its core library name as `Gambatte`:
[Libretro Gambatte documentation](https://docs.libretro.com/library/gambatte/).
