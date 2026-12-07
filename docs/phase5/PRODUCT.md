# Phase 5 Media Manager product specification

The December 6 master engineering handoff governs Phase 5. Each numbered item below maps to its approved decision.

1. Reference original media in a central library with metadata, artwork, reusable prepared assets, device collections and installation records. Never move, rename, modify or delete originals automatically. Reference compatible originals directly.
2. Ship a standalone Windows desktop application for local processing and physical SD sync. Keep future Linux portability possible. Exclude servers, browser management, remote clients, SMB and remote SD management.
3. Import files, multiple files and folders manually. Remember source locations and read local sidecars. Exclude automatic indexing, background scanning and Jellyfin.
4. Analyze and prepare on import in background jobs. Reuse compatible originals and prepared assets, optimize playback and storage, warn when prepared output is unexpectedly larger, and leave originals untouched.
5. Maintain offline-editable Blue, Purple and Green collections with shared central assets. Preview additions, removals and capacity.
6. Prefer local metadata and artwork, look up missing fields, and offer manual correction, artwork replacement and preview. Qualify providers for access, cost, rate, rights and match confidence. Meet handheld artwork requirements and review ambiguous results.
7. Manage entertainment only. Parent Center owns PIN, name, theme, volume, brightness, Wi-Fi, cheats, Easy Mode, modes, order and other settings. Windows never accesses STORAGE. Verify discovery and preference preservation.
8. Exclude saves backup, full card backup, recovery and maintenance. Protect saves, configuration and unrelated files.
9. Provide Media Library (Games, Movies, Music, TV Shows), Device Collections, SD Card Sync and Activity. Activity covers preparation, transfer, completion and errors. Use an approachable artwork-rich design.
10. Bulk-import ROMs, identify platforms where reliable, obtain titles and artwork, and review ambiguous platforms, missing art, unsupported formats, duplicates and uncertain arcade sets. Check FBNeo compatibility against the deployed core and matching set. Never download ROMs.
11. Preserve source picture proportions in preparation with no desktop aspect options. A separately authorized handheld change starts each movie/TV session in Stretch and cycles Stretch, Original, Crop on an available X or Y button with a transient indicator and no persisted choice.
12. Create named playlists natively with file/folder track import, reorder, playlist and track artwork, track reuse and collection assignment. Export the actual KiddOS contract. External M3U/M3U8 import is deferred.
13. Model shows, seasons and episodes, with season-folder import, numbering detection, title/order correction, artwork and batch preparation. Collections select whole imported seasons, which may contain a deliberately selected subset.
14. Register cards once using a unique on-GAMES identity, recognize them on insertion without fixed letters, and block observable clones or ambiguous identities. No runtime modification for registration.
15. Preview additions, removals, unchanged content and required/available storage. Require confirmation, skip unchanged data, block insufficient space, verify writes, remove only proven owned content, support safe retries and offer safe ejection guidance or a validated feature.
16. Start fresh. No reverse import or migration. Blue's current content remains protected. Develop against disposable folders and authorized fixtures.
17. Retain prepared assets permanently, show storage usage and track source changes/profile revisions. Collection removals do not alter the cache. No automatic eviction.
18. The owner chooses the library root for SQLite, generated metadata/art, prepared files and temporary media. Original paths stay in place; minimal app preferences may use Windows settings.
19. Use Python and PySide6 with portable application logic and isolated Windows storage, validate SQLite, and pin an isolated environment and packaging process. Keep the owner's Python installation.
20. Automate direct-reference, remux, audio-only transcode, full video transcode and actionable rejection. Hide encoding presets. Prioritize playback reliability, decoding cost, storage, quality and speed in that order. Use hardware encoding when beneficial and validated. Failed output never becomes ready. Physical playback establishes the final profile.

## Historical scope reconciliation

The old Phase 5 handoff and SD contract provisioning sections proposed device naming, Linux-side IDs, theme provisioning and offline PIN reset. Decision 7 and Decision 14 supersede those desktop proposals. Prior remote Parent Management/server work and approval controls are outside scope. The November 17 per-source aspect decision is superseded by Decision 11. The SD contract's content layouts and preference preservation remain relevant, subject to the [implementation audit](MEDIA-CONTRACT.md). Physical Phase 4.5 acceptance remains frozen.
