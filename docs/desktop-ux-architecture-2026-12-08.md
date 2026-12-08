# KiddOS Media Manager UX architecture

## Audit baseline

The UX branch starts at `4077e8c`, following the validated exFAT publication fix
and the Qt selection-refresh correction. Before the redesign, the desktop used
PySide6, SQLite schema version 1, shared media/preparation services, and a
transactional SyncEngine. The v1 `collection.device` and `card.device` columns
stored household names such as Blue, Purple, and Green; `Library.assign` and
registration rejected other names. The utility exposed separate engineering
tabs. Its selection-refresh defect and Blue's empty-marker retry behavior were
corrected and committed at the UX branch base before this architecture work.

## Dynamic profile and card model

- `managed_device.id` is a canonical UUID, independent of its editable name.
  The profile also stores an optional validated accent, creation time, last
  successful sync, and an archive timestamp.
- `collection.device` and the active `card.device` store profile IDs. Featured
  picks are one assigned, category-compatible item per device and category.
- The original dynamic-device migration introduced schema version 2 with no
  pre-created profiles. Artwork and network-source metadata advance to schema
  version 3 without adding any device profiles. A version 1 database is mapped
  from the distinct device keys already present in its collection, card, and
  related device-key tables. A truly empty v1 database remains empty.
- The migration runs under one SQLite write transaction with deferred foreign
  key checks. Before changing a real v1 library, SQLite's backup API creates a
  unique same-library backup; the backup is checked with `integrity_check` and
  `user_version` before the migration proceeds. Existing card identity,
  volume token, accepted manifest, collection rows, activity, preferences,
  transaction body, and intent rows are retained. The owner library is not used
  by development or automated tests.
- Card replacement is explicit. The old active registration and manifest are
  retained in card history; an in-flight transaction blocks replacement. A
  replacement gets a new identity and the device's existing collection. Profile
  removal archives the profile so card reservations, assignments, and recovery
  evidence remain recoverable. It never edits the card or shared assets.
- Device names are unique for clarity but never serve as a database key. Accent
  colors are optional and validated. Archived names remain reserved to avoid
  ambiguous restore behavior. Shared source media and prepared assets are
  deleted only when no library record references the prepared output or art;
  original sources remain in their original folders.

## Card registration and refresh

Volume tokens and hardware bindings remain the identity inputs; labels,
mountpoints, letters, and capacities are presentation or diagnostic values
only. Discovery recognizes a card only when the registered token and on-card
UUID marker agree and exactly one candidate matches. Existing reservation rows
with a missing marker and an empty accepted manifest remain eligible for the
explicit retry path. New compatible unregistered cards are presented as a
registration action. Every refresh captures `(token, binding, marker)` before
model rebuild and restores selection only if that exact single candidate still
exists. Device changes intentionally clear that selection. `QSignalBlocker`
prevents model rebuilds from being interpreted as user choice.

## Desktop navigation

The primary navigation is Overview, My Devices, Shared Library, Activity, and
Settings. Overview and My Devices use a scrolling, data-driven device list, with
a first-run welcome state and Add Device action. A device dashboard shows
connection, storage, pending sync, last sync, and Games, Movies, Music, and TV
Shows cards, including featured content and direct add/browse actions. Shared
Library stays available without a device. Its category filter exposes games,
movies, music tracks/playlists, and TV episodes/seasons. Music and TV container
creation follows the current category; a newly created playlist or season is
opened immediately for ordering. Shared assignments are chosen by device name
and preserve one media asset across collections.

Card selection restores only when the token, hardware binding, and marker are
unchanged. It clears on removal or identity change. A registered card must have
one exact marker match before preview or sync is enabled. Recovery, removal,
replacement, and card-registration actions are gated by the matching device and
card state. Import, preparation, and sync run outside the UI thread; cancel
stops preparation at a process boundary and sync at a recoverable transaction
boundary. The GUI reports a stopped import while retaining already imported
items.

## Current implementation and evidence

Schema v2, transactional v1 migration, backup verification, dynamic profile
lifecycle, replacement history, registration retry, device dashboards, shared
library workflows, preview gating, and cancellation are implemented on this
branch `ux/dynamic-managed-devices-2026-12-08`. Implementation commit
`dcf50fc` and this handoff's initial commit `fca69e4` are pushed to `origin`.
Automated interaction tests use actual Qt widgets with temporary
libraries and disposable filesystems. The exFAT service and Qt suites now run
on a verified 512 MiB loop image. Coverage includes new dynamic device
registration, a migrated Blue reservation, automatic recognition, selection
retention through polling, all four category exports, incremental removal,
collision refusal, transaction recovery, and preservation of synthetic saves,
preferences, runtime files, and unrelated files. The complete suite ran 55
tests: 53 passed and 2 were skipped for Windows junction behavior and the
opt-in transfer above 4 GiB. See the [exFAT acceptance report](overnight/2026-12-08-ux-exfat-acceptance.md)
for commands and evidence. Physical media acceptance has not been performed.
Windows packaging and GUI acceptance remain unverified.

Synthetic screenshots from the actual Qt windows and dialogs are retained in
ignored output at `build/ux-acceptance/screenshots/`.

## Artwork acquisition and network sources

Schema version 3 adds cached provider-search responses, reusable normalized
artwork assets, per-item attribution links, and track album/artist/MusicBrainz
tags. Version 2 databases are backed up and upgraded in a transaction before
the first GUI operation; version 1 databases first complete their existing
dynamic-device migration. The migration has fixture coverage and never uses
the owner's actual database in development.

Artwork requests run in the existing background task pool. Provider URLs are
restricted to dedicated media services. Game art uses exact Libretro
`Named_Boxarts` paths first, with local MAME title resolution and exact-title
ScreenScraper box art or flyer fallback. Movie art uses title-and-year results
from TMDB. Music uses embedded art first, then tagged Cover Art Archive IDs or
an exact MusicBrainz album/artist result. TVmaze exact show/season matches use
season images with show-art fallback. A single-album playlist inherits its
album cover; mixed playlists can use a locally generated collage. Broad image
search has been removed from automatic and ordinary cover searches.

TMDB and ScreenScraper credentials are optional and stored only in the host
operating-system credential store via `keyring`; plaintext fallback backends
are rejected. TMDB receives its token only in an HTTPS Bearer authorization
header. ScreenScraper's documented API requires developer credentials in its
query parameters, so KiddOS sends them only to the official HTTPS API host and
never includes them in cache keys, logs, or the library database. Provider
search responses expire. TMDB responses and artwork are refreshed within 150
days, under the six-month maximum in its terms. The GUI applies a sole
confident exact match and prompts with previews for ambiguous results. Manual
image selection remains available offline. Downloads are converted into the
existing local PNG store and identical assets are reused across items and
devices. Per-item provenance prevents identical bytes from displaying the
wrong credit. Playlist collages retain constituent credits.

Import dialogs keep source paths as `pathlib.Path` references. Linux CIFS
mount paths, Windows UNC paths and mapped drives go through the host Qt file
picker. Original source media is never copied into the local library or
modified; compatible media is read from the source during sync, while only
required prepared output and artwork are cached locally. Missing shares leave
the path reference intact and report a reconnect/retry message. The application
does not implement SMB credentials, network discovery, or a separate share
client. The shared code continues to use platform adapters for removable-card
discovery and safe removal, and discovers FFmpeg/FFprobe per host. Windows
packaging and physical validation remain post-Christmas work; Windows path
representation has unit coverage, not a Windows runtime acceptance claim.

Provider selection, access, licensing, rate limits, live checks and known
coverage gaps are recorded in the [artwork/provider assessment](desktop-artwork-and-network-sources.md).
The latest full desktop suite and its explicit exFAT skips are recorded in the
[artwork/network acceptance report](overnight/2026-12-08-artwork-network-acceptance.md).

## Visual rationale and limits

A persistent sidebar keeps the main destinations visible. The device dashboard
repeats the handheld's four content categories and makes featured content,
collection counts, connection, and storage legible together. Artwork leads
content browsing while titles and preparation status remain readable. Accent
colors identify profiles without tying them to a particular household or
fixed device count. Recovery details stay available from the device's sync
view when needed.

The desktop workflows are exercised visually at 1180 by 780 pixels with
synthetic artwork and media, and sync workflows have now been exercised on
disposable exFAT. Windows DPI behavior and native appearance have not been
qualified, and no physical owner media acceptance has been performed. The
provisioning entry point still opens CLI guidance rather than a graphical
destructive setup wizard. These remain release gates; automated exFAT results
do not establish physical acceptance.

## Preserved boundaries

The KiddOS catalog and slot contracts, four fixed handheld categories,
preparation profile, no-overwrite publication, card identity checks, accepted
manifests, interrupted-sync recovery, unowned files, saves, preferences,
Windows adapter, and provisioning CLI remain unchanged in purpose. Ordinary
sync never formats a card or enters its STORAGE partition. Provisioning remains
a separate privileged CLI workflow until its integration can be completed and
qualified safely.
