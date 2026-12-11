# Game Assistance data and attribution

The primary offline catalog is under `catalogs/<catalog-sha256>/`. It was
generated from [libretro/libretro-database](https://github.com/libretro/libretro-database)
commit `349eee8f742f3990570f210b2f15da7614acab88`; the matching No-Intro DAT
files come from that same commit. Its package includes the upstream
CC BY-SA 4.0 license, attribution, reproducible checksums, and the generated
catalog. The executable pins the catalog digest and verifies each selected
cheat-data block before use. See that package's `NOTICE.md` and `LICENSE`.

The original loose GB/GBC `.cht` files remain for compatibility with earlier
KiddOS builds. They are upstream data under the same license. The generated
catalog contains exact raw-ROM identities for the supported console families;
it excludes ambiguous revisions, unsupported formats and files whose only
codes are upstream placeholders such as `??`. No ROM data is included. Arcade
is intentionally excluded pending exact archive-set matching and a verified
FBNeo-native activation path.
