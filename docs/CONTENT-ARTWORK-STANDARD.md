# KiddOS Game Artwork Standard

Use original front-of-box artwork as the preferred image for console and
handheld games. Prefer North American editions when they are available.

For arcade games, prefer the original promotional flyer artwork or official
cover artwork. Do not use gameplay screenshots or title-screen captures as the
default substitute for representative box or promotional art.

The existing KiddOS artwork grid preserves source aspect ratios and fills the
unused part of each tile with the active theme. Keep the platform badge at the
top right and the category badge at the bottom right as separate UI overlays;
do not bake either badge into source artwork. Keep original artwork files
unchanged when preparing or importing content.

For the temporary Blue development library, a private 45-image replacement
package was deployed as generation `20261211T012400Z-boxart`. The images were
matched to exact game titles using Libretro's `Named_Boxarts` set for console
and handheld games, preferring North American editions when indexed. The five
existing Neo Geo Pocket front covers were retained. Arcade games use exact
shortname promotional flyer matches from ArcadeDB. All 50 entries were
visually reviewed; no title lacked a suitable match. Provider, match, source
URL, dimensions and SHA-256 are recorded in the private development update
manifest outside this repository. This private content is not part of release
packaging. The owner physically accepted the Blue artwork update at generation
`20261211T012400Z-boxart`.

Artwork is contained in the existing grid tile without changing the source
image's aspect ratio. The active theme fills unused tile space. Do not stretch,
crop, or bake platform/category badges into imported artwork. The original
ROM collection and its artwork remain unchanged; the package targets only
Blue's disposable test-library sidecars.

The private Blue Arcade flyer copies are reduced proportionally to a 512 px
maximum edge for the 720x720 artwork tiles. The full flyer remains visible;
the original source downloads and ROM collection are unchanged.

Apply this preference during Christmas content preparation and when designing
future artwork discovery, matching and import flows in KiddOS Media Manager.
