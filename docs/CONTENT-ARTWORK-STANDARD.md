# KiddOS Game Artwork Standard

Use original front-of-box artwork as the preferred image for console and
handheld games. Prefer North American editions when available. For arcade
games, prefer original promotional flyers or official cover artwork. Do not
use gameplay screenshots or title-screen captures as the default substitute
for representative cover art.

## Image preparation

- The longest edge must be no more than 720 pixels.
- Preserve the source aspect ratio. Never upscale an image.
- Keep the complete source image visible inside the grid tile; use the active
  theme to fill unused space.
- Keep platform and category badges as separate UI overlays. Never bake them
  into imported artwork.
- Keep imported originals unchanged. Generate resized derivatives
  proportionally and keep their source/provenance records with the content
  management workflow.

## Provenance and quality

Record the provider or creator, source URL or collection, match rationale,
source and derivative dimensions, and a SHA-256 digest for each imported
image. Check that the image matches the exact game or media entry. Review
orientation, transparency, color profile, decode errors, and crop before
acceptance. Do not import personal artwork or media into public source,
issues, or release artifacts without documented permission.

These are preparation rules. Supported formats, naming, folder association,
alpha/animation behavior, failure handling, cache limits, memory use, and UI
performance remain acceptance work tracked in issue #10. Physical performance
measurement must wait for Green bring-up.
