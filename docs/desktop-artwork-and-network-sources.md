# Artwork acquisition and network media source assessment

**Assessment date:** 2026-12-08
**Branch:** `ux/dynamic-managed-devices-2026-12-08`
**Primary deployment:** Arch Linux; the same Python/PySide6 core remains the Windows target. Windows packaging and physical acceptance are deferred until after Christmas.

## Provider decision

The implementation uses standard-library HTTPS requests and the already bundled
PySide6 image reader. It adds no provider SDK, account requirement, API key,
native dependency, or Linux-only shared-core dependency.

| Workflow | Provider | Access and matching | Limits and reliability | Rights and attribution | Product behavior |
|---|---|---|---|---|---|
| Games | [Libretro thumbnail repositories](https://github.com/libretro-thumbnails/libretro-thumbnails) | Public raw image paths; no account. Exact imported ROM basename and system directory are the match keys. Optional local MAME `-listfull` resolves arcade short names. | Coverage depends on exact database naming and existing artwork. Individual repository paths are stable while the project and branch remain available; the old thumbnail host has returned 404 for tested paths, so the implementation reads the maintained GitHub repository directly. | Images are submitted by third parties and can have different rights. Do not bundle them in the application. The cache stores a per-user copy and links back to the repository. | Auto-apply a reachable exact basename match. If it is missing, offer user-confirmed Openverse results and manual image selection. |
| Movies and game fallback | [Openverse API](https://api.openverse.org/v1/) | Anonymous API access is supported; no key is required for normal individual searches. The API exposes titles, creators, licenses, source pages, and a thumbnail endpoint. | Rate limited; anonymous search is intended for ordinary use, not bulk catalog scraping. Results can be irrelevant, and Openverse explicitly says it does not verify license accuracy. | Each item needs its source/creator/license attribution. Openverse requires the app to say it uses the Openverse API and is not endorsed or certified by Openverse. | Movie results are always parent-confirmed because the API does not supply reliable film release-year identifiers. Previews use Openverse's own HTTPS image endpoint. The user sees the license and source before applying a result. |
| Music | [MusicBrainz](https://musicbrainz.org/doc/MusicBrainz_API) and [Cover Art Archive](https://musicbrainz.org/doc/Cover_Art_Archive/API) | No API key for read-only public lookups. Embedded covers and tagged release MBIDs are preferred. Without an MBID, an exact album/artist lookup is used; duplicate releases are offered for selection. | MusicBrainz documents a maximum average of one request per second per IP and requires a meaningful User-Agent. Public services can return 503 during load. Search results are cached for 30 days. | Cover Art Archive imagery remains copyrighted by its respective rights holders; it is fetched on demand and never bundled. The UI identifies the MusicBrainz release. | Use embedded art first, then exact Cover Art Archive release art. Single-album playlists inherit a track's album cover; mixed playlists use a local artwork collage where track art exists. |
| TV seasons | [TVmaze public API](https://www.tvmaze.com/api) | No account or key for public endpoints. Search by show name and season number; use season artwork where present and fall back to show art. | Free API limit is at least 20 calls per 10 seconds per IP; results are cached by TVmaze for 60 minutes. Service is best-effort. Search can return multiple shows with the same name. | TVmaze API data is CC BY-SA and requires attribution/link-back. Artwork itself retains the rights of its source. The About section links to TVmaze and the selected item shows provider/source details. | Auto-apply one exact unique show match. Duplicate show names (including different premiere years) open a preview chooser. |
| Optional movie metadata | TMDB was evaluated and excluded from the default path. | A developer must register for an API key. | No SLA; terms and access rules can change. | TMDB requires its logo and a prescribed notice for free noncommercial use; commercial distribution requires a separate license. No developer credential is embedded and ordinary parents should not need to register for an account. | Not used by the shipped workflow. A future optional provider would require a separate product and licensing decision. |

Openverse has free anonymous access, but its own terms require respect for each
source site's terms, attribution for CC-licensed items, and clear Openverse
non-endorsement language. Its documentation warns that it does not guarantee
that an indexed work's license is accurate. The application displays the
creator, reported license, source page, and generated attribution before an
uncertain result is used. It searches one imported item at a time and does not
scrape result pages or recursively enrich folders. See [Openverse terms](https://docs.openverse.org/terms_of_service.html) and [API access documentation](https://api.openverse.org/v1/).

MusicBrainz read access needs a meaningful User-Agent and must stay at or below
one request per second; the provider throttles abusive clients with HTTP 503.
The app sends a versioned User-Agent and schedules album searches in its single
background worker. See the [MusicBrainz API](https://musicbrainz.org/doc/MusicBrainz_API) and [rate-limit guidance](https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting).

TVmaze permits public endpoint use, recommends caching images in desktop
clients, and licenses metadata as CC BY-SA. It documents a 20-request-per-10s
free limit and requires attribution. See [TVmaze API terms and limits](https://www.tvmaze.com/api).

Libretro documents the `Playlist_Name/Named_Boxarts/Game_Name.png` convention,
the filename replacement rules, and that its thumbnail server is periodically
updated from the GitHub repository. Coverage is exact-name driven and arcade
promotional art may stand in for box art. Images have no uniform redistribution
license, so Media Manager does not bundle them. MAME's `-listfull <pattern>` is
an optional local metadata source for arcade short names; the application does
not install or require MAME. See the [Libretro repository](https://github.com/libretro-thumbnails/libretro-thumbnails), [Libretro thumbnail guide](https://docs.libretro.com/guides/roms-playlists-thumbnails/), and [MAME list commands](https://docs.mamedev.org/commandline/commandline-all.html).

## Cache, database and matching behavior

Library schema v3 adds:

- Track album, artist, and MusicBrainz release fields from FFprobe tags.
- Expiring provider search results in SQLite (Openverse: 24 hours; TVmaze:
  one hour; MusicBrainz: 30 days).
- A shared URL-to-normalized-PNG artwork cache and provider metadata table.
- A per-item artwork-source relation so identical image bytes do not merge
  different creators, licenses, or source pages. Playlist collages retain all
  source credits used to make them.

An upgrade from schema v2 creates a verified `library.sqlite3.pre-v3-*.bak`
before the transactional migration. Schema v1 first uses the existing verified
pre-v2 backup and dynamic-device migration, then the pre-v3 backup/migration.
Development tests use isolated temporary libraries; the owner's actual library
is not opened or migrated.

Downloaded content is bounded by response size and image-pixel limits, checked
with Qt's image reader, converted to the existing local PNG format, and cached
by content hash. Search requests include names, years, platform labels, or
MusicBrainz IDs only. No ROM, movie, episode, or audio data is sent to a
provider. Local NFO titles, sidecar art, embedded track art, cached results and
manual image selection continue to work offline. A search failure leaves the
library record intact and offers a retry or manual image selection.

High-confidence matches are limited to exact Libretro filename paths, a
unique exact TVmaze show name/year, or a tagged MusicBrainz release ID. Openverse
matches and duplicate show/release matches require parent selection. The
application does not claim the result is correct just because a provider
returned it.

## SMB and network source media

The local SQLite database, artwork and prepared output remain on the selected
local library volume. Individual source files can be selected using the native
Qt file dialogs from Linux-mounted SMB/CIFS paths, Windows UNC paths, and mapped
drives. The database retains the absolute host path; source media is referenced
in place and is not copied or modified. When transcode is required, only the
prepared output is cached locally. Direct-compatible media is read from its
source during synchronization. If a share is disconnected, source records
remain in the library and import/preparation/sync reports that the location
needs reconnection. There is no SMB client, credential store, share discovery,
or operating-system-specific workflow in the shared core.

`pathlib.Path`, Qt's native host file picker, and host FFmpeg/FFprobe discovery
handle path and executable forms. Tests cover a disposable mounted-share-like
directory reference, persistence after disconnection, and `PureWindowsPath`
UNC/mapped-drive forms. This is platform-independent coverage, not Windows
runtime or physical SMB acceptance. The Windows storage adapters and
no-overwrite behavior are left intact; Windows packaging/installer and
physical device acceptance remain post-Christmas work.

## Acceptance evidence

Controlled live checks on 2026-12-08 used temporary SQLite libraries and
synthetic source filenames. No ROM, movie, audio, TV episode, owner library,
or physical card was used.

- Libretro: exact synthetic filename for `Super Mario Bros. (1985-09-13)`
  resolved to the NES repository path; the PNG downloaded, decoded, and entered
  the temporary cache.
- Openverse: query `The Wizard of Oz (1939)` returned two image candidates with
  creator/license data; the API-hosted preview downloaded and validated.
- TVmaze: `Friends`, season 1 returned six name matches; results included a
  season-specific 1994 image and same-name 1979/2021 shows. No result was
  silently assigned because the title alone was ambiguous; the first preview
  downloaded and validated.
- Cover Art Archive: a known Abbey Road release MBID returned a front-cover
  image that downloaded and validated. This verified the tagged-MBID path; no
  MusicBrainz search was required for that request.
- MusicBrainz public search returned HTTP 503 during a separate probe, which is
  handled as an unavailable-search message and remains a known availability
  limitation.

Deterministic Qt tests use mocked provider responses and interact with actual
widgets for all four categories, ambiguous-match correction, Search again,
manual fallback, unavailable results, network errors, image attribution/cache
reuse, and a complete four-category sync to a disposable card directory.
Provider tests verify cache hits avoid a second image download. Current suite
counts, skipped exFAT tests, earlier disposable-loop exFAT evidence, and
physical/Windows limits are recorded in the [artwork/network acceptance
report](overnight/2026-12-08-artwork-network-acceptance.md). Automated tests do
not constitute physical SD or Windows acceptance.
