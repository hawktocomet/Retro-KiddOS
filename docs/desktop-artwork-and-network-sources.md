# Media-specific artwork acquisition

**Updated:** 2026-12-08
**Branch:** `ux/dynamic-managed-devices-2026-12-08`
**Primary deployment:** Arch Linux; the Python/PySide6 application core and
provider clients remain platform independent.

## Product rule

Artwork is selected only from a provider record for the requested media title
or release. General-purpose image search was removed from game and movie cover
search. A downloaded or decodable image is not treated as evidence that the
image belongs to the requested entertainment. If a provider cannot make a
media-specific match, the application reports that no verified cover was
found and offers its existing local-art fallback.

Provider work runs in the existing background executor. Searches send only
local title/year/platform/tag metadata. ROM, movie, episode, and audio bytes
are not uploaded. Downloaded assets must be bounded, HTTPS, match a supported
image signature, pass Qt image decoding, and convert into the existing shared
PNG cache. Manual artwork is preserved unless the user explicitly replaces it.

## Provider assessment

| Media | Provider and role | Matching decision | Access, availability, rights |
|---|---|---|---|
| Games | Local EmulationStation `gamelist.xml` first; [Libretro Named_Boxarts](https://github.com/libretro-thumbnails/libretro-thumbnails) for eight cartridge systems; [ArcadeDB](https://adb.arcadeitalia.net/service_scraper.php) for arcade | An individual ROM import checks its containing collection for a matching XML path and safe, existing artwork. If none is available, the application loads and persists the selected Libretro repository's `Named_Boxarts` paths, then matches exact, basic-normalized and improved-normalized titles. Candidate image URLs use the actual indexed path; fuzzy/manual results always require review. Arcade uses the exact MAME-style short name and prefers authentic flyers, then ArcadeDB title images. Search terms edited by the user are passed to the backend. Original media is not modified. | Libretro and ArcadeDB require no end-user API keys, Skyscraper executable or ScreenScraper credentials. Index caching reduces repeated GitHub requests; stale indexes are used only as a bounded offline fallback. Artwork rights remain with their contributors/respective owners; ArcadeDB attribution is retained with the result. Do not bulk scrape. |
| Movies | [TMDB API](https://developer.themoviedb.org/docs/getting-started), primary | Search by inferred title and release year. Keep only exact normalized title/year results with an actual `poster_path`. A unique exact year match may auto-apply; duplicate releases remain selectable. The image host and poster size are obtained from TMDB `/configuration`. | The user supplies an API Read Access Token in Settings. Official docs specify the token is sent as `Authorization: Bearer`. Free developer use is for non-commercial purposes with attribution; commercial use requires a separate license. TMDB requires its approved logo and the exact notice shown in About. No SLA is promised. Search responses expire after 30 days and TMDB artwork is refreshed within 150 days, below the six-month cache maximum in its terms. |
| Music | Embedded audio art first; then [MusicBrainz](https://musicbrainz.org/doc/MusicBrainz_API) and [Cover Art Archive](https://musicbrainz.org/doc/Cover_Art_Archive/API) | Prefer embedded cover and tagged release MBID. Otherwise require exact album + artist results; duplicate edition choices are not auto-applied. A single album playlist uses that cover; mixed playlists use a local collage from cached track covers. | Public read search needs no API key, a meaningful User-Agent, and an average of no more than one MusicBrainz request per second. Cover images remain with their rights holders and are fetched only for the user's library. |
| TV | [TVmaze API](https://www.tvmaze.com/api) | Exact show and premiere-year match, plus the requested season number. Prefer the season image; fall back to the selected show's own poster. Duplicate show names remain choices. | Public endpoints do not require an account or key. Metadata is CC BY-SA and attributed in About; artwork keeps its original rights. Respect the documented rate limit and cache API results. |

The final Games acceptance report records all nine supported systems, live Qt
import/search/selection/persistence/device-assignment results, the owner’s
former failure cause, the owner-authorized collection benchmark, and remaining
identification limits. Synthetic cartridge fixtures contain headers only and
do not establish hash-based matching. See
[Games artwork final acceptance](overnight/2026-12-08-games-artwork-final-acceptance.md).

ScreenScraper and EmulationStation research supports a title/hash identification
workflow rather than image keyword search. EmulationStation's ScreenScraper
adapter maps the arcade system to ID 75 and uses file size plus hashes when
available; its result parser chooses preferred media categories and regions.
ScreenScraper's official API separates `media_boitier_2d_*` box art from
`media_flyer_*` artwork. KiddOS keeps that provider optional and does not use it
as a prerequisite for ordinary game artwork. See the [EmulationStation ScreenScraper adapter](https://github.com/batocera-linux/batocera-emulationstation/blob/master/es-app/src/scrapers/ScreenScraper.cpp)
and [ScreenScraper game-search and media fields](https://www.screenscraper.fr/webapi2.php).

Other candidate research: TheGamesDB offers title/hash metadata and box art but
requires another API key; it does not replace the exact Libretro path or the
ROM-specific ScreenScraper fallback. SteamGridDB is better suited to PC
launcher art than handheld ROM identification. Neither is currently needed for
the requested acceptance cases.

TMDB references: [application authentication](https://developer.themoviedb.org/docs/authentication-application),
[image URL construction](https://developer.themoviedb.org/docs/image-basics),
[API FAQ, terms and required attribution](https://developer.themoviedb.org/docs/faq).
The required notice is: “This product uses the TMDB API but is not endorsed or
certified by TMDB.” Users obtain the personal read token by signing into TMDB,
opening account **Settings → API**, applying for a developer key, and copying
the **API Read Access Token** after agreeing to TMDB's terms. KiddOS does not
bundle a key. Credentials are stored only in the operating-system keyring;
plaintext keyring fallbacks are rejected. The ScreenScraper API requires
developer credentials, requested through its forum; users can register for an
account at [ScreenScraper](https://www.screenscraper.fr/), then enter the
developer ID and password in the same provider settings dialog.

## Storage and offline behavior

The SQLite database retains short-lived search responses. Validated images are
normalized to PNG in the local shared cache and reused across device
collections. Source attribution remains attached per item. TMDB cache entries
expire at least 30 days before the documented six-month ceiling. No artwork
provider is needed to reopen the library offline: manually selected covers,
embedded music art, and already-cached covers remain available. A network
failure leaves the media record unchanged and produces a concise retry or
manual-selection message.

The source media and generated preparation files remain as described in
[network media-source behavior](desktop-ux-architecture-2026-12-08.md). In
particular, SMB sources are referenced in place and never changed by artwork
lookups.

## Acceptance evidence

Automated relevance regressions use deterministic provider fixtures and actual
Qt widgets. They reject title collisions, enforce year matching, validate
ScreenScraper box-art/flyer selection, reject generic image hosts, and verify
that credentials are never placed in TMDB URLs. Live acceptance evidence for
Bubble Bobble, TwinBee, TMNT, Sailor Moon, three albums, and three TV seasons
is recorded in [the artwork relevance report](overnight/2026-12-08-artwork-relevance-acceptance.md).
TMDB movie acceptance remains pending a user-configured API Read Access Token;
the report lists the secure setup and live rerun. ScreenScraper fallback was
tested with fixtures only. No private API token or provider image is committed.
