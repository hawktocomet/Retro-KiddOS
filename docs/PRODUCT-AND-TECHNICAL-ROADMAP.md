# Retro KiddOS Product & Technical Roadmap

**Status:** Historical roadmap; Christmas direction supersedes conflicting gates
**Last consolidated:** December 11, 2026
**Scope:** Product decisions and deferred architecture research, not an active implementation queue

**Supersession note (December 5, 2026):** For the Christmas 2026 release, the
current child experience, supported-system scope, deployment authorization,
and Phase 3 status are defined by
[`CURRENT-PRODUCT-DIRECTION-2026-11-30.md`](CURRENT-PRODUCT-DIRECTION-2026-11-30.md)
and [`PHASE3-HANDOFF.md`](PHASE3-HANDOFF.md). This roadmap preserves the
earlier discussion as historical context; its older single-feature Home,
Sega Master System, multiplayer, and approval details are not current release
instructions.

## Christmas release direction — December 11, 2026

The current goal is two stable, fully populated handhelds: Blue and Purple.
Green becomes the development console after Christmas. Blue is the only
authorized development device. Follow
[`CURRENT-PRODUCT-DIRECTION-2026-11-30.md`](CURRENT-PRODUCT-DIRECTION-2026-11-30.md)
and the consolidated
[`Christmas stabilization record`](overnight/2026-12-11-christmas-release-stabilization.md)
for accepted behavior and remaining physical gates.

Media Manager development, independent reproducible factory-image work,
kernel/DTB/driver modernization, permanent wireless hardware corrections,
multiplayer, and new platforms are deferred. Historical statements below that
describe these as the next phase or a Christmas gate no longer authorize work
or block Christmas qualification. Preserve their research and artifacts.

## Historical factory integration checkpoint — December 7, 2026

This checkpoint records the earlier integration plan only. Media Manager and
independent factory-image work are deferred until after Christmas. Neither is a
current release gate. No card was flashed as part of the December 11 work.

## Phase 4 requirements and Phase 4.25 correction — December 5, 2026

These requirements were implemented, deployed to Blue, and physically accepted
by the owner. The implementation and evidence are recorded in
[PHASE4-HANDOFF.md](PHASE4-HANDOFF.md).

## Christmas 2026 closeout — Phase 4.5 — December 6, 2026

Phase 4.5 is complete and frozen after physical acceptance on Blue. Its final
music and automatic Pocket Mode behavior, including the six pocket-lock
checks, is recorded in [PHASE4.5-HANDOFF.md](PHASE4.5-HANDOFF.md). The proven
backlight solution uses the stock Linux kernel with the accepted Linux DTB
LDO1 regulator ownership correction; the exact artifact, checksum, build
procedure, compatibility record, and offline rollback are preserved there.
The latest accepted UI and hardware-service artifacts are installed on Blue.

The former Phase 5 Media Manager contract and readiness requirements are
retained in
[PHASE5-MEDIA-MANAGER-HANDOFF.md](PHASE5-MEDIA-MANAGER-HANDOFF.md), but
implementation is deferred until after Christmas. It is not a release blocker.
No image build or card write was authorized by the December 11 task; Purple and
Green remain untouched.

### Phase 4 — Parent Center

- Use spacious vertical settings navigation and make individual game settings
  explicit and discoverable.
- Keep Direct Play / Choose & Play independent for each category.
- Treat every valid installed item as available in Choose & Play; keep
  collection ordering on the handheld and content curation in the future
  Media Manager.
- Save configuration automatically and confirm consequential actions.
- Enforce maximum volume and maximum brightness in the hardware service.
- Keep Wi-Fi management parent-only. Wi-Fi is off by default in the final
  release; development connectivity remains available during development.
- Use a four-digit Parent PIN with recovery through a physical SD-card utility.
- Provide read-only Device Information and fixed disabled Home tiles for
  unavailable categories.

### Phase 4.25 — Parent Center simplification

Physical Phase 4 review found that handheld content administration had become
too complex. The governing principle is: curate on the computer, configure on
the handheld, and play without complications. Remove handheld approval,
hidden-content, bulk, platform-filter, and unnecessary sorting controls. Each
category presents Home Mode plus Select Item in Direct Play or Arrange in
Choose & Play. Games expose an artwork-based Game Settings list, Master Easy
Mode, and validated system-style summary. Keep predictable controls: Up/Down
selects vertical rows, Left/Right adjusts numeric values or explicit
horizontal choices, A opens/confirms, and B backs out or cancels.

### Phase 4 — game visual styles

- Add curated effects appropriate to each supported game system, with a
  per-system default and optional per-game override.
- Keep original appearance as the default. Candidate styles include LCD grids,
  CRT scanlines, classic Game Boy green, and soft-pixel filters where
  appropriate.
- Expose only effects physically validated on this hardware. Full-speed
  gameplay takes priority; do not add an unrestricted shader browser.

### Phase 4 — appearance

- Centralize theme definitions and share them across every screen. Extract the
  accepted Home Blue palette as the initial theme source.
- Initial themes: Blue, Purple, Green, Pink, Red, Orange, Teal, and Graphite.
- Themes may change backgrounds, panels, selection styling, accents, icons,
  and playback indicators. They do not change artwork, layout, or navigation.
- Apply theme changes immediately and persist them automatically. Do not add
  the full theme selector during the Phase 3 correction assignment.

### Phase 5 — desktop Media Manager

- Maintain the complete computer-side master library and decide which valid
  items are installed on each handheld. Installation must satisfy the existing
  content, format, core, artwork, and path-validation contracts. Do not
  synchronize handheld approval lists; valid installed content is available.
- Preserve handheld category modes/order, Direct Play assignments, PIN,
  restrictions, Wi-Fi preferences, themes, identity, native saves, and resume
  checkpoints during content sync.
- Associate individual track artwork during ingestion, extract embedded art,
  retrieve artwork from metadata when available, allow manual selection and
  replacement, and preview artwork before transfer.
- Preserve offline playback from locally stored artwork.
- Support Parent PIN reset through physical SD-card access.
- Support device naming and theme selection during provisioning.
- Follow the safe offline PIN-reset and `device-id.conf` /
  `device-name.conf` contracts in
  [SD Card Data Contract v1](SD-CARD-DATA-CONTRACT-v1.md).

This document records product direction, architecture, historical decisions, and deferred ideas. Recording an idea here does not automatically make it an implementation commitment.

## Current direction — two independent projects

The project now has two related but independently useful parts. Their responsibilities and transition boundaries are documented in [`PROJECT-BOUNDARIES.md`](PROJECT-BOUNDARIES.md).

### Retro KiddOS — immediate product priority

The immediate priority is a reliable, child-friendly experience on the existing FunnyPlaying Retro Pixel Pocket firmware. Preserve the working stock-firmware integration and build on the tested device-side frontend and parent-management capabilities.

Christmas progress must not depend on first producing a custom firmware image. Do not freeze useful product work for the sake of image-building infrastructure, and do not destabilize the working device setup to pursue the longer-term platform.

Near-term work should be judged by whether it makes the devices easier for the children to use and easier for parents to manage. Keep the implementation small and practical.

### Retro Pixel Foundation — independent platform direction

The longer-term platform effort is a transparent, reproducible, independently buildable foundation for the Retro Pixel Pocket. It should provide hardware support, operating-system/runtime integration, shared device capabilities, documented interfaces, dependency provenance, and developer build instructions.

The Foundation must be useful without KiddOS. KiddOS should become a replaceable reference frontend that uses public Foundation interfaces rather than defining or owning the platform.

A reproducible flashable image remains an important Foundation deliverable, but it is a separate workstream—not a prerequisite for Christmas KiddOS progress. Existing firmware-image research and artifacts remain valuable technical evidence. See [`CUSTOM-IMAGE-ARCHITECTURE.md`](CUSTOM-IMAGE-ARCHITECTURE.md).

### Working rules

- Keep the current stock-firmware path working while the Foundation is developed separately.
- Do not move or rewrite source code merely to make the conceptual split look complete. Establish and test interfaces before migration.
- Preserve existing source changes, backups, forensic artifacts, and working device state.
- Keep current emulator/core behavior—including the intentional Gambatte prototype integration—unless a demonstrated product need justifies changing it.
- Prefer small, reversible steps. Do not perform destructive cleanup, firmware flashing, or device deployment without explicit approval.

## 1. Product vision

Retro KiddOS is a simple, child-friendly entertainment experience for the FunnyPlaying Retro Pixel Pocket. The immediate goal is practical family use by Christmas 2026: children should be able to turn on their handhelds, choose something familiar, and play or enjoy their media with as little adult assistance as possible.

> Every hour we spend developing should make it easier for you and your kids to play games together. If it doesn't, we probably shouldn't be building it.

The broader principle applies to games, music, movies, and TV: development should make it easier for the children to enjoy their devices. Prefer existing firmware capabilities over custom infrastructure. Avoid technically interesting work that does not improve the family experience.

### Product priorities

1. A reliable, understandable experience for children.
2. Easy independent use, especially for the younger child.
3. Easy parent management from a phone or computer.
4. Family multiplayer where supported.
5. Practical offline operation.
6. Minimal custom code and administration on the handheld.

The project is not intended to replace the underlying firmware, emulator stack, or media players.

## 2. Child-facing handheld experience

The current product design is a deliberately simple Home screen with four directly assigned featured items in a 2×2 grid:

- One game.
- One movie.
- One music playlist.
- One TV show season.

This is the current Stage 3 design, following earlier games-only and media-category prototypes. Home is not a category browser: selecting a feature launches or plays it directly. The child-facing interface should require minimal reading, navigation, and adult assistance. Keep the dark navy and bright-blue visual direction, prominent artwork, and predictable physical controls.

The normal child-facing interface must not expose network configuration, media-library administration, theme editors, or other parent tools. Parent Center is an adult-facing management area, not child navigation.

### Featured content and library

The stored SD-card library is separate from the four featured Home assignments:

| Home feature | Assigned content |
|---|---|
| Game | One game |
| Movie | One movie |
| Music | One playlist |
| TV | One season of a show |

Replacing or clearing a feature changes only its assignment; it must not delete or move the underlying media. Parent Center reuses the existing library discovery and assignment workflow, but its UI, data model, and persistence must implement one featured item per category—not four slots per category.

### TV seasons

A TV show folder contains shared artwork at its root and separate season subfolders (for example, `Season 01/` and `Season 02/`). Each season is independently assignable in Parent Center and should have a readable display name such as “TMNT Season 1”. Selecting the Home TV feature launches only the assigned season and plays that season's episodes in order.

### Controls and navigation

- D-pad: navigate.
- A: select.
- B: back where a child-facing subview requires it.
- Start: system menu.
- R: open the separate Multiplayer page.
- L: return to Home from Multiplayer.
- Select + Start: exit a running game and return to KiddOS.

The current branch is under active development on Blue. Treat the design above as the target specification, not proof that every flow is implemented or hardware-verified.

### Game library scope and curation

Round 1 systems are limited to:

- Game Boy
- Game Boy Color
- Game Boy Advance
- Arcade
- Super Nintendo
- Sega Genesis / Mega Drive
- Sega Master System
- Nintendo Entertainment System

Do not expand the system list unless the project scope changes.

Curate games for realistic independent play by a three-year-old and/or six-year-old: simple controls, forgiving gameplay, and minimal reading. Maintain distinct lists for:

- Three-year-old independent play.
- Six-year-old independent play.
- Shared/overlap games suitable for parent-supported multiplayer.

Pokémon is an important consideration for the six-year-old. Distinguish titles currently manageable with limited reading from reading-heavy titles that may become more rewarding as reading skills improve.

Historical note: this paragraph described an earlier prototype. The maintained implementation now has a shared device-side game catalog, parent-managed game assignment, artwork workflows, and live carousel updates. See `README.md` and `docs/ARCHITECTURE.md` for current application status. The custom-image architecture document preserves earlier firmware packaging research.

### Music, movies, and TV

Music may be organized as playlists, albums, or individual tracks. Movies may be organized into collections or genres. TV may be organized by show, season, and episode. The precise child-facing playback controls and navigation remain future design work.

MPV has already been demonstrated playing a 720 × 720 H.264/AAC test clip with sound on the device. This is useful proof of playback capability, not validation of a complete movie or TV experience.

Content preparation should primarily happen on the parent's computer, not on the resource-constrained handheld. The intended workflow is to keep originals in the parent's library and prepare device-ready copies for transfer. A local companion service may be needed alongside the browser interface for filesystem access, FFmpeg conversion, metadata/artwork work, compatibility checks, and synchronization. This is an architectural direction, not a commitment to a particular implementation yet.

The successful Totoro encode provides a starting point for a repeatable movie profile:

- H.264 video.
- AAC stereo audio.
- 720 × 720 output with square pixels.
- CRF 21.
- Medium preset.
- 160 kbps audio.

Aspect-ratio handling must be an explicit per-source choice; do not blindly stretch every source. Preserve originals and verify converted files.

For content to be assignable to a child's experience, it should be both **usable** on the target device (the required player/runtime exists and the content is in a supported format) and **recognizable** (it has a title, relevant metadata, and suitable artwork). Content can remain in the parent's library while it is being prepared or awaiting metadata/artwork.

## 3. Parent Mode on the handheld

Parent Mode is a hidden, PIN-protected area for essential on-device administration.

### Implemented and verified on the blue Retro Pixel Pocket (November 17–18, 2026)

- Parent Mode is hidden and PIN-protected.
- The default PIN is initialized on first use; parents can change it after entering the current PIN.
- PIN data is stored locally as a salted SHA-512 crypt hash, with restrictive directory/file permissions.
- Parent Center has three entries: Remote Management, Wi-Fi Settings, and Change Parent PIN.
- Remote Management reports whether the LAN management server is running and lets parents start or stop it locally.
- Wi-Fi Settings reports Wi-Fi radio power and connection state, and provides a single action to turn Wi-Fi on/off.
- Wi-Fi state is read from ConnMan; power changes use `connmanctl enable wifi` and `connmanctl disable wifi`.
- A compact Wi-Fi connected/disconnected indicator appears beside the battery indicator.
- Remote Management is independent of Wi-Fi power. This was tested by turning Wi-Fi off and back on locally, then confirming Remote Management still worked.
- Parent Mode, Remote Management, Change PIN, Wi-Fi controls, and the indicator were deployed and physically tested on the blue device.

The PIN is a practical child-proofing measure, not a security boundary against someone with root or physical filesystem access.

### Wi-Fi configuration — complete and frozen

- Parent Mode can scan for available Wi-Fi networks and display selectable results.
- Parents can select open or secured networks and connect through ConnMan.
- Secured-network password entry uses an on-screen QWERTY keyboard with letter-case and symbol layouts, space, backspace, clear, and connect actions.
- Connection progress and results are reported in the UI.
- The complete flow—scanning, selection, password entry, and connection—was tested on the blue Retro Pixel Pocket.
- A saved-network switching test exposed a ConnMan D-Bus `NoReply` timing case: the connection could complete at the wireless layer even though the request callback timed out.
- The helper now polls the requested service after `NoReply` and reports success only when ConnMan reaches `ready` or `online`; it does not reinterpret `NoReply` as an authentication failure.
- Switching between the two saved home networks was re-tested successfully on the blue device on November 19, 2026.
- Deployed and verified November 18–19, 2026. The workflow is frozen unless real-world use exposes another problem.

Parent Mode should remain small. Media-library administration and broader configuration belong in the browser management interface.

## 4. Phone/computer management interface

The phone or computer should be the primary place where parents configure and manage KiddOS. **The handheld is the player; the browser is the management console.**

The intended management experience is a local web application served by the handheld over HTTP on the local network. It should work without internet access when the phone/computer and handheld share a LAN.

### Management capabilities

The browser interface is intended to handle:

- Uploading and organizing games, music, and movies.
- Browsing the stored media library.
- Assigning existing library items to the featured choices available in each child-facing experience.
- Replacing slot assignments without deleting stored media.
- Editing or confirming titles, descriptions, metadata, and artwork.
- Retrieving metadata and artwork on the parent device where practical.
- Theme customization: colors, artwork, visual style, and layout options.
- Broader device configuration and maintenance as those needs become clear.

The browser is also the preferred place for media identification and preparation. The parent device should handle metadata/artwork retrieval, tag extraction, previews, edits, and confirmation before transferring prepared media to the handheld. The handheld should not need internet access or scraping services to manage its local library.

A browser-only workflow may have limitations for some metadata sources or file operations. A small companion application could be considered if browser capabilities prove insufficient; this is not a current commitment.

### Server and frontend separation

The management HTTP server should run independently of the SDL frontend. Restarting or crashing the child-facing interface should not unnecessarily take down the management service.

The server should provide a small local API and serve the browser interface. The SDL frontend reads the active slot/configuration data and presents the selected content. Exact API routes, authentication/session details, and configuration file formats remain to be designed.

Because the server is reachable on the local network, access control and safe handling of uploads and configuration changes must be considered during implementation. The Parent Mode PIN is for on-device access; browser-side authorization details still need a deliberate design.

### Why this approach

The handheld has limited resources, an older Linux environment, and a small 720 × 720 display. A lightweight HTTP service plus browser-based UI keeps the device-side implementation small while allowing a much richer management experience on modern phones and computers.

Most of the management interface can be developed and tested on a regular computer before it is deployed to the handheld.

## 5. Networking strategy

The multiplayer gameplay path is now based on a demonstrated dedicated peer-to-peer Wi-Fi link between handhelds, while preserving ordinary home Wi-Fi for internet access and SSH.

### Verified two-device result

- Blue hosted and Purple joined over the dedicated `p2p0` link.
- Both devices retained home Wi-Fi and SSH over `wlan0`.
- Direct P2P round-trip latency averaged approximately 23 ms with no observed packet loss in the test.
- Sailor Moon (FBNeo) connected successfully through RetroArch netplay; gameplay felt good.

This establishes a working two-device direct-networking path and a successful two-player game test. It does not establish an automated KiddOS discovery, pairing, host/join UI, or three-player gameplay.

Do not regress the normal `wlan0` connection while integrating P2P. Do not treat router Wi-Fi as the proven gameplay transport: the earlier router-based netplay experience had poor performance. Keep network setup and recovery understandable for parents, and keep the child-facing join flow simple.

## 6. Multiplayer

Multiplayer is a separate child-facing page, not a fifth Home feature or a media category.

- R opens Multiplayer.
- L returns to Home.
- The page contains a curated collection of games that support multiplayer across handhelds, not every installed game.
- The curated list must be consistent across devices so players can select the same title.
- The eventual flow should make hosting and joining straightforward and require minimal adult intervention.

### Christmas 2026 acceptance goal

Three-player arcade multiplayer is a required Christmas 2026 goal:

- Dada on Green.
- Daughter on Blue.
- Son on Purple.

TMNT is the aspirational first three-player game. The required technical test is one host plus two clients playing together on three physical devices. This remains unverified; do not describe it as complete until demonstrated.

### Development sequence

1. Finish and test the child-facing Home and Parent Center assignment model on Blue.
2. Implement the curated Multiplayer page and host/join experience using the proven direct P2P path.
3. Verify two-device operation through the KiddOS UI.
4. Test one-host/two-client arcade play on three devices, starting with TMNT if its core supports the required player count.
5. Once Blue is stable, clone its SD card to Purple and Green and validate the cloned devices.

## 7. Technical architecture at a glance

| Area | Handheld | Parent phone/computer |
|---|---|---|
| Child experience | SDL interface and playback | Not required |
| Media storage | Stores local media | Uploads and organizes |
| Active slots | Reads/applies assignments | Creates and edits assignments |
| Metadata/artwork | Displays prepared assets | Retrieves, previews, edits |
| Themes | Loads/applies selected theme | Creates and customizes themes |
| Network | Connects and exposes local services | Configures through Parent Mode or browser when reachable |
| Management | Lightweight HTTP server/API | Browser management UI |
| Playback | Uses existing firmware players/emulators | Prepares media and manages library |

Conceptually:

**Parent browser → local HTTP API/server → media library and configuration → KiddOS SDL frontend**

The management server should remain independent of the SDL process. Each handheld manages its own local library and configuration; the same phone or computer can manage each device separately.

## 8. Historical implementation status snapshot

The following records the state documented during the earlier device-first development phase. It is not a complete description of the current frontend, hardware service, or management server. For current KiddOS software status, see `README.md` and `docs/ARCHITECTURE.md`. The hardware-service deployment record is in `docs/HARDWARE-SERVICE-MIGRATION.md`.


### Verified on the blue Retro Pixel Pocket

- SDL frontend launches through the existing firmware startup mechanism.
- Four-game selection screen and Selected Game screen work.
- D-pad, A, B, Start, and game-exit controls work as intended.
- Games launch through the existing firmware and return to KiddOS.
- System menu and shutdown confirmation work.
- Battery percentage and charging status are displayed.
- Wi-Fi connection status is displayed beside the battery indicator.
- Parent Mode Wi-Fi Settings reports radio power/connection state and turns Wi-Fi on/off through ConnMan.
- The device has connected to the home Wi-Fi network.
- MPV has played a 720 × 720 H.264/AAC test clip with sound.
- Hidden, PIN-protected Parent Mode is deployed and working.
- Parent Mode can start/stop the LAN management server through the installed control script.
- Remote Management can be disabled without disconnecting Wi-Fi; continuous ping remained active during testing.
- Change PIN flow is deployed and working.
- Wi-Fi power controls and the Wi-Fi indicator are deployed and working on the blue device.
- Remote Management was re-tested after Wi-Fi was switched off and restored; the controls remain independent.
- Saved-network switching was re-tested successfully after correcting delayed ConnMan `NoReply` handling.
- The SDL frontend source has been reorganized into focused battery, game-launch, Wi-Fi, parent-management, and power services, with shared models separated from the UI controller.

### Not yet implemented or fully validated

- Further Wi-Fi edge cases and automatic reconnection behavior, deferred unless real-world use exposes a problem.
- Full media-library administration beyond the currently implemented game catalog, artwork, and active-slot workflows.
- Browser-based theme customization.
- Automatic network priority/fallback behavior.
- Phone-hotspot fallback.
- IBSS/ad-hoc direct networking.
- Multiplayer workflows.
- Full-length movie playback and a complete music experience.
- Validation on the purple and green handhelds.

The current frontend is a working prototype validated on one blue device. Do not assume its startup hook or deployment procedure is ready for the other devices without reviewing device paths and recovery steps.

## 9. Priorities and deferred work

This section preserves priorities from the earlier prototype period. For the
Christmas 2026 release, the closeout and next-workstream status above supersede
it: music and Pocket Mode are accepted, Phase 4.5 is frozen, and the finalized
Phase 5 Media Manager handoff is the next work item, subject to owner
authorization.

### Immediate KiddOS priority

- Keep the existing blue-device experience stable while preparing the blue, purple, and green devices for practical family use.
- Improve the child-facing game selection and launch experience only where it reduces friction for the children.
- Keep parent management reliable and straightforward.
- Validate the actual family workflows before adding more infrastructure.
- Protect the working stock-firmware compatibility path.

### Foundation work — separate, longer-term workstream

- Define and document the public boundary between applications and device/platform capabilities.
- Inventory existing firmware dependencies, hardware assumptions, and licensing/provenance.
- Make the Foundation build reproducible from documented prerequisites and legally distributable inputs.
- Keep the Foundation independently useful and buildable without KiddOS.
- Treat a flashable image as a Foundation deliverable, not a gate on KiddOS product progress.

### Deferred product capabilities

- Music, movie, and TV library browsing and child-facing playback experiences.
- Parent-computer content preparation, conversion, metadata/artwork resolution, and synchronization.
- Phone-hotspot fallback and automatic network priority switching.
- IBSS/ad-hoc and other direct device-to-device experiments.
- Full multiplayer pairing and game-specific testing.
- Advanced theme editor and broad device configuration.
- Emulator/core management in the remote management interface. This is post-MVP; retain the current intentional Gambatte prototype behavior for now.

### Explicit project guardrails

- Do not build a large custom OS when the existing firmware can do the job.
- Do not put the full media manager or theme editor on the handheld.
- Do not make internet access a requirement for local playback, local management, or local multiplayer.
- Do not delete library media just because a slot assignment changes.
- Do not let network transitions interrupt an active game.
- Do not pursue IBSS/direct networking ahead of the known-working home Wi-Fi path.
- Do not let infrastructure work displace the Christmas goal: children should be able to use their devices easily and enjoy games together.

## 10. Open design questions

These questions are intentionally left open rather than prematurely specified:

- What exact physical shortcut opens Parent Mode, and how is the PIN entered?
- What local hostname/address will parents use to open each device's management page?
- What authentication/session model should protect browser-side administration on the LAN?
- What API and on-device configuration format should connect the server, media library, slot assignments, themes, and SDL frontend?
- How should Music albums/playlists and Movies browsing/playback work for children?
- Which metadata/artwork sources and parent-side preparation workflow are practical?
- What network manager/configuration mechanism is safest on the shipped firmware?
- Which multiplayer titles and emulator cores can reliably communicate?

Resolve these when their implementation becomes the next useful step, not as prerequisites for keeping the current prototype usable.

## Historical snapshot: Management Server v0.3.0

This section preserves the earlier v0.3.0 read-only inventory milestone. It is superseded by the current management-server implementation, which includes game-catalog management, artwork workflows, and live slot updates. See `README.md` and `docs/ARCHITECTURE.md` for current KiddOS state. The earlier firmware-image investigation is retained as historical research in `docs/CUSTOM-IMAGE-ARCHITECTURE.md`.


**Status: deployed and tested on the blue Retro Pixel Pocket, November 17, 2026.**

The independent LAN management server now provides a read-only inventory of the handheld's stored games and movies.

Implemented:
- Server version 0.3.0.
- `GET /api/library` returns games, supported-system counts, movies, and summary counts.
- Game inventory scans only the configured Round 1 systems: GB, GBC, GBA, arcade, SNES, Genesis/Mega Drive, Master System, and NES.
- Genesis and Mega Drive directories are presented as one combined system.
- XML game metadata is used when valid, with filename fallback.
- Save files and unrelated embedded game audio are excluded.
- Movie inventory scans `/storage/roms/movies`.
- Music is explicitly shown as not configured; no unsupported music inventory is inferred.
- Dashboard displays the handheld, network, battery, and management-server status alongside the media library.
- The API remains read-only. No upload, delete, or active-slot modification operations have been introduced.

Validation:
- Local syntax and fixture tests passed.
- Local API and dashboard checks passed.
- Deployed to the blue handheld and verified version 0.3.0 and HTTP 200 dashboard response.
- The live dashboard was opened successfully from the user's computer and independently from the user's wife's laptop.

Deployment details:
- Dashboard: `http://192.168.0.89:8081/`
- Device service: transient `kiddos-management-test.service`
- Live directory: `/storage/.kiddos-management-test-20261117`
- v0.2 backup retained at `/storage/.kiddos-management-backup-v02-before-v03-20261117`

The Android Chrome Nearby devices permission requirement remains deferred. The current LAN browser-management approach stays in place; do not start a companion-app or browser redesign effort without revisiting priorities with the user.

The small Wi-Fi status icon beside the handheld battery indicator also remains deferred.

This milestone validates the core architecture: the handheld stores and applies information, while a phone or computer provides the management interface.

### Distribution and licensing guardrails

A reproducible flashable image remains a Foundation goal, separate from the immediate KiddOS application work.

Before distributing an image or bundled software, audit the exact source revisions and every component. Preserve third-party licenses, notices, and source-offer obligations. Distinguish the right to use or build software from the right to redistribute vendor binaries, firmware, ROMs, BIOS files, or artwork. Do not bundle content without explicit redistribution rights.
