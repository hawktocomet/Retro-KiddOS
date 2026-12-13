# Phase 5A feasibility report and review handoff

**Result:** Ready for architecture review. Windows development and desktop encoding are feasible. The handheld compatibility profile, provider credentials and physical SD execution remain release gates.

## Workstation and tooling evidence

- Clean entry at d7dd7001cfb22c61d16e412bbd3bafd27647a933 on feature/phase5-media-manager. Local origin tracking ref and release/christmas-2026 also pointed to that baseline. Git 2.49.0 and Codex CLI 0.173.0.
- Windows 11 build 26300, CPython 3.14.0 x64, 33,455,329,280 bytes RAM (31.2 GiB). AMD Radeon RX 7800 XT driver 32.0.32029.2010 plus integrated Radeon. Approximately 619 GB free on C: at entry. FFmpeg and FFprobe absent from PATH at entry.
- PySide6/Qt 6.12.1, SQLite 3.50.4, pip 25.2. Qt Windows platform, event loop heartbeat, background SQLite transaction, rollback after constraint failure and native single-file/multi-file/folder window launch and cancellation passed. Successful selections were not exercised in the unattended test. The interactive probe allows selection using temporary fixtures. No second Python install was needed.
- PyInstaller 6.22.3 one-directory frozen Qt and SQLite smoke test passed on this workstation. The version pins reproduce the environment. A clean Windows machine, artifact signing and bit-for-bit repeatability are separate packaging work. Use one-directory packaging and dynamically loaded Qt DLLs as the starting proposal, collect licenses and replacement/source materials appropriate to redistribution. Keep the FFmpeg subprocess build independently tracked with matching source/build configuration and notices if bundled. [Qt licenses](https://doc.qt.io/qtforpython-6/licenses.html) · [FFmpeg licensing](https://ffmpeg.org/legal.html)
- FFmpeg and FFprobe 9.1 Gyan Windows x64 Essentials release, GPLv3 build with libx264 and AMF. ZIP SHA-256 B9BBBB3ACECE000CBEEC994F856649354E52C773807841E78908374B24D658FD matched publisher's SHA-256. Kept isolated under ignored build/phase5a. [FFmpeg distribution links](https://ffmpeg.org/download.html) · [Gyan Windows builds](https://www.gyan.dev/ffmpeg/builds/)

## Measured feasibility

Generated 10 s, 960x540 at 30 fps FFV1/PCM input, 10,615,757 bytes. Both H.264 Main level 3.1 MP4 paths output 640x360, 16:9, yuv420p, AAC stereo and validated duration. Probe and complete desktop decode passed for every output. Times are single-run elapsed encode/remux wall clock including FFmpeg launch and filtering. AMF used the Windows runtime successfully; the adapter executing the hardware path was not independently measured. Rates were nominally 1.2 Mbps video and 128 kbps audio. Synthetic content and differing rate control limit any quality or speed conclusions.

| Path | Seconds | Output bytes |
| --- | ---: | ---: |
| libx264 + AAC | 0.334 | 1,664,676 |
| H.264/AAC stream-copy remux | 0.023 | 1,661,006 |
| Audio-only AAC | 0.101 | 160,528 |
| AMD AMF H.264 + AAC | 0.443 | 1,678,143 |

Historical Blue SDL evidence includes a 120.04-second 720x720 H.264/AAC run to EOF with zero reported frame drops, and an owner-tested TV sample at five minutes with a single startup output drop and temperatures below 63 C. Full movie and unaltered episode endurance remain open. The DRM comparison was worse and hardware decode remains unproven. [Phase 2 acceptance](../PHASE2-ACCEPTANCE-2026-12-05.md)

WSL Ubuntu host tests passed for library data, catalog refresh, Parent Center content, music workflow, music artwork resolver, media playback workflow, media playback gamepad and MPV output config. No device playback occurred.

Read-only inventory found one online USB MBR disk with a 2,147,483,648 B FAT32 first partition, 5,351,932,416 B unrecognized second partition and 23,735,566,336 B third partition. The healthy GAMES exFAT volume had 23,732,584,448 B volume size, 21,495,644,160 B available and 32,768 B allocation units. Layout matches prior Blue inspection. This is corroboration of layout, with physical card identity unverified. No physical card contents were written or inspected. A simulated 64 MiB copy plus flush, pre- and post-publish SHA-256 verification took 0.139 s on local storage. Injected partial failed hash, retry published correctly, an unrelated save sentinel was unchanged, and two simulated root markers exposed a duplicate. This experiment does not measure exFAT throughput or power-loss durability. Multi-GiB files, live hotplug, simultaneous cards, real flush/ejection and full journal fault matrices remain validation work.

## Provider qualification

Local first for all types. Consider embedded tags and art, matching images, and recognized NFO/XML metadata. Bound parsing and image decoding, use local titles as search hints, and preserve provenance. Optional provider calls send only minimal public search terms or identifiers. Do not transmit filenames with private paths, catalog inventories, media bytes, or credentials to an unrelated party. Cache permitted results and back off from network errors and HTTP 429. Offline permits local/manual completion. Art coverage and matching quality require a curated public-title fixture set in the implementation phase.

| Candidate | Access, licensing and match proposal |
| --- | --- |
| Libretro database and thumbnails | Local checksum-to-name and platform matching for cartridges. Public thumbnails by associated title and system, with missing images and region variants possible. No authentication for public static assets. Respect host limits and verify separate rights for database sources and image reuse before bundling. [Libretro database guide](https://docs.libretro.com/guides/databases/) |
| ScreenScraper | Candidate game metadata and artwork supplement. Developer credentials and account/quota policies apply, with quotas varying by access. Confirm permission, capacity and permitted use before qualification. Stronger lookup with recognized checksums and systems, uncertain title hits need review. [ScreenScraper API](https://www.screenscraper.fr/webapi2.php) |
| TMDB | Movies and TV. Developer API credential and attribution for free noncommercial use. Match movie title/year and show/season/episode against candidate IDs. Respect 429 and cache terms. Posters may be absent and provider access terms do not settle independent image rights. [TMDB FAQ](https://developer.themoviedb.org/docs/faq) · [TMDB rate limits](https://developer.themoviedb.org/docs/rate-limiting) |
| MusicBrainz and Cover Art Archive | Public reads, descriptive User-Agent, one MusicBrainz request per second. Use tags, artist, release, track and duration together, prefer known release IDs. Core metadata is CC0 with supplemental fields under separate terms. Release artwork availability varies, and images have separate rights. Missing playlist art goes to owner review. [MusicBrainz API](https://musicbrainz.org/doc/MusicBrainz_API) · [Data license](https://musicbrainz.org/doc/MusicBrainz_Database/License) · [Cover Art API](https://musicbrainz.org/doc/Cover_Art_Archive/API) |

Provider research used public documentation. Live credential-dependent hit rates and terms for packaged artwork remain unqualified. Prefer local plus TMDB and MusicBrainz/CAA when appropriate, local checksum data and vetted thumbnail lookup for games. Defer ScreenScraper activation until access and terms are clear. Require exact structured evidence or owner review for collisions, uncertain regions, remakes and editions.

## Open review and validation items

- Review the proposed Qt/SQLite structure, fixed-width playlist export and disclosure that reordering can reset the affected track's resume reference. Existing Parent Center preferences and stable installed paths remain protected. Approve 5B explicitly to begin production implementation.
- Before integrating credentialed lookup, confirm the preferred account/key route and permitted image caching. Paid services are outside scope. Prepare a representative public-title benchmark before selecting thresholds.
- Before physical work, authorize a disposable or designated SD test card. Measure >4 GiB transfer, pulled-copy recovery and ejection on exFAT with synthetic fixtures. Confirm startup refresh, preferences and save preservation, representative game launches, full movie/TV playback, music playlists and decoder/thermal limits with the owner. No prior Phase 4.5 acceptance needs repeating.
- Arch evidence needed for 5C/5D/5F, from existing records where available or a separately authorized passive capture of accepted Blue: exact MPV version/build and SDL VO capabilities (property list for video-aspect-override, keepaspect and panscan), current installed MPV inputs and X/Y evdev codes, playable historical FFprobe profiles and dropped-frame/thermal logs, matching FBNeo deployed binary hash and source revision plus the matching arcade DAT, and effective RetroArch savefile/savestate paths and sort options. Provide sanitized records without ROM or media payloads. Exact installed capabilities remain unverified here.
- Decisions taken during 5A: PySide6 Essentials as the minimal Widgets dependency, Gyan Essentials for the encoder trial, PyInstaller one-directory for feasibility, fsynced hashes and a dual-record journal as the sync design proposal. Software encoding is the provisional default from a small generated test. No final encoding, provider or packaging commitment.

See [product specification](PRODUCT.md), [media contracts](MEDIA-CONTRACT.md), [architecture and roadmap](ARCHITECTURE.md), [engineering ledger](LEDGER.md), and [reproduction](../../tools/phase5a/README.md).
