# Approved Visual Asset Integration

## Source and validation

The owner-supplied `KiddOS-Asset-Pack.zip` was extracted to a temporary
workspace and inspected. Archive SHA-256:

`71d1ddc4525032ee3529750c56be667343882195b1b562aa7e2f280c8eb1e7a6`

All 119 archive checksum records passed. The pack supplies a full-color,
240×96 RGBA atlas with ten 48×48 platform icons, ten original 720×720 bezels,
and eighty themed variants. The repository checksum set records all 91
runtime artwork files (ten base bezels, eighty themed bezels and one platform
atlas) in `design/kiddos-bezels/APPROVED_RUNTIME_ASSETS.sha256`.

The artwork was copied unchanged. The atlas is not color-modulated; KiddOS
continues to color only the badge background from the active theme. Existing
tile geometry, the bottom-right category badge, and the approved artwork remain
unchanged. The Master System fallback asset is unchanged and Master System
support was not added.

The supplied palette reference matches all eight actual `ThemePalette.hpp`
background and accent colors. The supplied bezel openings match the existing
accepted viewport dimensions exactly. The catalog generator checks canvas
bounds, requires a completely transparent opening, verifies the full alpha
mask and verifies that every themed variant has the same opening geometry.
The accepted viewport bias remains unchanged. Horizontal and vertical Arcade
use their separate manifest entries.

Theme artwork remains under `design/kiddos-bezels/themes/<Theme>/`. Runtime
assets use catalog-generated flat names such as
`.kiddos-ui-assets/kiddos-bezel-gb-pink.png`. This preserves compatibility
with Blue's immutable authorized-update policy, which allows UI asset files
directly inside `.kiddos-ui-assets` and rejects nested runtime destinations.
The gameplay launcher and Parent Mode preview both use the generated catalog;
the preview resolves the corresponding source path from that same record.
Future bezel variants therefore require catalog and packaging data, not
launcher changes.

## Previews

Production SDL renderers produced:

- 24 actual 720×720 Choose and Play previews using local representative game
  artwork, all ten platform icon cells and all eight theme palettes:
  `Build-Workspace/build/game-platform-icon-previews/`.
- 280 actual 720×720 Home, content, Parent Mode and Game Visual Settings
  previews across all eight themes, including all ten themed bezels and both
  Arcade orientations:
  `Build-Workspace/build/home-header-previews/`.

Each directory contains a `SHA256SUMS` file for the current preview set.
Rendered images show the platform icon at its actual 48×48 badge size, retain
the bottom-right category badge, and show artwork aspect-fit over the active
theme. The bezel previews use the production Parent Mode renderer and shared
viewport resolver.

## Tests and build

Passed focused checks:

- `home-badge-packaging-test.py`: source checksums, all ten icons, all eighty
  theme variants, alpha, viewports and palette equality.
- `gameplay-bezel-catalog-test.py` and gameplay viewport resolver tests.
- Runtime authorized-update tests, including flat themed assets, rejected
  nested destinations, interrupted staging, corruption recovery and rollback.
- Artwork grid, game launch profile, deployment contract, factory provisioning
  and development provisioning tests.
- Both preview generators validated the expected image dimensions and counts.

The KiddOS UI cross-compiled successfully for AArch64. SHA-256:

`443c863a2fc9ea038cca617c82c302e8420d74b6394f982addffd50867b790b2`

No factory image was built and no SD card was written.

## Blue deployment

Blue was updated through the existing persistent runtime update protocol. The
first read-only preflight correctly stopped before writing when a shell hash
command replaced the preflight's positional path list. The preflight now uses
a non-mutating hash helper, with a regression check for that path-list bug.
The succeeding transaction staged and activated 95 checksum-verified files.

- Generation: `20261210-192033-134532`
- UI: `443c863a2fc9ea038cca617c82c302e8420d74b6394f982addffd50867b790b2`
- Platform icon atlas: `4be939bc25fa05ab9783445ac00e499a386ef6146d721f5df84f871e3573fafb`
- Home badge: `8592c47c049f7ba593c031e3fe6e55faf3d0071381382c7d7ad8880a7f1ac33e`
- Generic fallback bezel: `906d6b3b1a01f3a6ccee63cbe8d3e7bf3271dc1a45fcf282595a787145990322`
- Themed bezels: 80; aggregate installed hash record:
  `42eda9ccdadc1a756de9470fbeabeebf288c6818d49fa4a345c521ef30a51d39`
- Active update manifest:
  `ed7a5e314668021252df6a3fe84af2e767a215cfa1c611b0e4e2d1d18a4a2f56`
- Preserved hardware service:
  `b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24`

The deployment transaction's post-install checks verified the UI and all
theme-asset hashes, the 95-entry active manifest, Home, runtime integrity,
hardware, ConnMan, SSH and both storage mounts. A later read-only SSH check
passed independently: all 95 installed files matched their recorded sizes
and SHA-256 values, the update manifest validated, and RetroArch was inactive.
The first independent SSH retry timed out while Blue was reconnecting; ping
and SSH subsequently recovered. No reboot or additional device writes were
performed. KiddOS Home remained the active frontend. The owner then reported
that the new assets all work.

GAMES is exFAT and reports the expected deployed image files with mode 0755
despite the update manifest recording 0644 for artwork. The bytes, sizes and
integrity manifest all validate; no live permissions were changed outside the
authorized update flow.

### Rollback

The transaction retained the previous executable, badge, fallback bezel,
platform icon atlas and all previous base bezels. All eighty theme variants
were absent before deployment; their per-file baseline and rollback state is
stored at:

`/storage/roms/.kiddos-runtime-updates/20261210-192033-134532/.theme-bezel-state`

The previous active runtime manifest is retained at:

`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-192033-134532`

To restore the previous authorized generation:

```sh
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261210-192033-134532
systemctl restart kiddos-runtime-integrity.service
systemctl restart kiddos-home.service
```

The known-working UI rollback copy is
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-192033-134532`.
The previous artwork copies use the suffix
`.pre-ui-update-20261210-192033-134532` beside their installed files.

## Artwork preference for future content work

Console and handheld games should use original front box art, preferably North
American editions. Arcade games should use original promotional flyers or
official covers. Keep source artwork untouched, preserve aspect ratio, fill
unused grid space with the active theme, and retain both UI badges. This is
documented for Christmas preparation and future Media Manager work in
`docs/CONTENT-ARTWORK-STANDARD.md`. The temporary test library artwork was not
replaced.

## Acceptance status

The owner physically accepted the integrated assets. No image rebuild, SD flash,
kernel change or edits to Purple or Green were made. Changes remain in the
worktree and have not been committed; the release worktree instructions
require an explicit commit request.
