# Approved KiddOS gameplay bezel assets

The ten approved bezel artworks are supplied unchanged in `themes/<Theme>/`.
The matching base-color originals remain at the catalog root as fallbacks.
All eight current themes are supplied: Blue, Purple, Green, Pink, Red, Orange,
Teal and Graphite. The older Master System artwork and catalog entry remain
unchanged because Master System is not a supported KiddOS platform.

`viewports.json` is the source of truth for the 720×720 canvas and transparent
gameplay openings. Its `theme_assets` maps select the artwork by theme; adding
an asset variant changes catalog data and packaged files, not game-launcher
logic. Geometry and theme variants are checked by
`tools/release-image/generate-gameplay-bezel-catalog.py`.

The source files stay under `themes/<Theme>/`. Factory packaging and the
authorized runtime updater place each one at the flat path
`.kiddos-ui-assets/kiddos-bezel-<platform>-<theme>.png`. This matches the
existing immutable runtime integrity allowlist, which accepts artwork directly
inside `.kiddos-ui-assets` but rejects nested destinations. The generated
catalog contains both names: gameplay uses the packaged filename, and Parent
Mode previews load the corresponding source file from this catalog mapping.

The supplied originals and all eighty themed images are byte-for-byte copies
from the owner-approved `KiddOS-Asset-Pack.zip`. Their source checksums are
recorded in `APPROVED_RUNTIME_ASSETS.sha256`. The theme color reference is
`theme-palette-preview.json` and is checked against `ThemePalette.hpp`.

Do not run the retained legacy procedural preview generator to replace these
approved runtime assets. The supplied platform icon atlas is stored at
`device/working-ui/assets/platform-icons/platform-icons.png` and retains its
illustrated colors without theme modulation.
