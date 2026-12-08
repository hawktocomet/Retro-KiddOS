# KiddOS Phase 5 — Media Manager Handoff

> Phase 5A documentation and feasibility now live in the [Phase 5A review handoff](phase5/FEASIBILITY.md). The [approved product specification](phase5/PRODUCT.md) supersedes this historical handoff's device provisioning and PIN recovery proposals. Production implementation requires explicit Phase 5B authorization.

**Historical status at Phase 4.5 closeout:** Product and configuration contract finalized; desktop utility is
not implemented. Phase 4.5 is physically accepted and frozen. Phase 5 has not
started and requires explicit owner authorization.

**Desktop UX follow-up — December 8, 2026:** the owner authorized a desktop
Media Manager redesign before physical media acceptance. Dynamic device
profiles, the database migration, current Qt workflows, testing, and remaining
acceptance gates are documented in the
[desktop UX architecture handoff](desktop-ux-architecture-2026-12-08.md). This
work does not change handheld UI, OS, firmware, or the approved media contract.

**Updated:** December 8, 2026
**Depends on:** Accepted Phase 4.25 Parent Center simplification, accepted
Phase 4.5 music/Pocket Mode baseline, and
[SD Card Data Contract v1](SD-CARD-DATA-CONTRACT-v1.md)

## Product boundary

The governing principle is **Curate on the computer. Configure on the
handheld. Play without complications.** The Media Manager owns the complete
computer-side master library and determines which valid content is installed
on each handheld. Parent Center controls per-device presentation and device
settings; it does not maintain a content approval list.

Do not add an approval-list editor or approval synchronization to the Media
Manager. Every valid installed item is inherently available in that category's
Choose & Play collection. A Direct Play tile presents one independently
assigned installed item; other installed content remains on the handheld but
is not presented through that tile.

## Media ingestion and installation

- Keep the computer-side master separate from device copies. Installation
  selects files from the master and places them under the documented
  `/storage/roms` category folders.
- Reuse the existing supported extensions, platform/core checks, artwork
  requirements, stable ROM-root-relative paths, and TV-season model. An item
  that fails validation must not be installed as playable content.
- Preserve original media artwork. Games, movies, playlists, and TV seasons
  remain discoverable through the existing native scanner.
- Installing valid content makes it available automatically. Existing manual
  collection order is retained and newly discovered items append
  deterministically. A new collection starts alphabetically. The Media
  Manager must not sort or rewrite an existing handheld collection order.
- Removing content from a handheld may remove only files the Manager can
  prove it installed and owns. It must never delete the computer-side master,
  untracked owner content, saves, checkpoints, or configuration to recover
  space.
- The child-facing Home remains four fixed categories. Empty collections stay
  in place and appear disabled; no install changes Home layout.

## Handheld configuration contracts

The Media Manager must preserve device preferences during ordinary content
sync. In particular, preserve `slots.conf`, `experience.conf`, music session
state, game progress, native saves, assistance settings, restrictions, Wi-Fi
preferences, PIN, theme, device identity, and all rollback artifacts.

`experience.conf` V5 is the current handheld format. It stores, for Games,
Movies, Music, and TV Shows in that fixed order:

1. `D` (Direct Play) or `C` (Choose & Play).
2. A count and that many quoted ROM-root-relative references in Choose & Play
   presentation order.

The final line stores the music shuffle flag only. Playlists always loop; there
is no repeat setting. There is no approval, hidden-content, platform-filter,
or sorting-mode field. The
Direct Play assignment remains in the first slot for its category in
`slots.conf` (`KIDDOS_SLOTS_V1`). Do not infer a replacement assignment if the
stored item is missing. Let Parent Center report that it is unavailable so the
parent can choose a valid installed item explicitly.

When content is installed or removed, preserve the existing experience file.
KiddOS reconciles its collection order against valid installed catalog items
on startup: missing paths are omitted from presentation and new paths append
in deterministic title/path order. Do not replace the file with a newly
generated alphabetical list.

`/storage/.config/kiddos/music-state/` is player state, not media metadata.
Each playlist's `KIDDOS_MUSIC_STATE_V1` `.conf` record stores one last-session
absolute track path and position. Its filename ID is the 64-bit FNV-1a hash of
the canonical playlist directory path. It is not a per-track bookmark list.
Reopening the playlist resumes that session; deliberate track changes start
the selected track at zero. Per-playlist `.options` files retain shuffle only.
Legacy V1 options discard repeat during atomic upgrade to V2. Content installation, artwork replacement, and
track metadata refresh must preserve these files and must not rewrite them as
a side effect.

Before migrating an old V1/V2/V3/V4 experience file, KiddOS keeps
`experience.conf.pre-v5` in the same configuration directory. Never overwrite
or delete this rollback copy as part of content sync. Migration does not
rewrite `slots.conf` or game settings. See the data contract for the complete
V3 compatibility behavior.

## Provisioning formats

These formats are reserved for Phase 5. Phase 4.25 Device Information still
uses the actual hostname and does not read them.

### Device identity

`/storage/.config/kiddos/device-id.conf`:

```text
KIDDOS_DEVICE_ID_V1
<lowercase canonical UUID>
```

Generate a UUID once during provisioning. Ordinary content sync and device
rename preserve it. If it is malformed or missing on an already provisioned
device, report the problem; do not silently issue a replacement identity.

### Device name

`/storage/.config/kiddos/device-name.conf`:

```text
KIDDOS_DEVICE_NAME_V1
"<UTF-8 display name>"
```

The display name is 1–32 printable Unicode characters and contains no
control characters or line breaks. Renaming changes only this file and must
preserve the unique device ID. Until runtime support is added, the handheld
continues to display the real system hostname.

### Theme

Provision `theme.conf` using its existing `version=1` and `theme=<name>`
contract. Valid names are Blue, Purple, Green, Pink, Red, Orange, Teal, and
Graphite. Write through a same-directory temporary file and atomic rename.
Missing configuration means Blue. Do not install downloaded themes or theme
assets.

### Offline PIN recovery

Recovery requires physical SD-card access on a desktop. Remove only
`/storage/.config/kiddos/pin.hash` (relative to the mounted Storage partition).
The next KiddOS initialization creates the default PIN, which the parent can
change through authenticated Parent Center. Preserve all other settings,
content, identity, restrictions, Wi-Fi credentials, native saves, and resume
checkpoints. Do not provide a broad reset or recovery master PIN.

### Atomic writes and file modes

New provisioning files use mode `0600`, a temporary file in the destination
directory, flush, and atomic rename. Never expose PIN material in logs or
diagnostics. If a write or validation fails, keep the old file and report the
failure without claiming success.

## Phase 5 acceptance boundaries

- Device naming/identity provisioning, library curation and transfer, and
  offline PIN reset are Phase 5 work; this handoff does not implement them.
- Do not alter kernel, firmware, wireless drivers, controller mappings, or
  child-facing collection behavior as part of the Media Manager.
- Keep installed content and the master library separate, show installation
  scope before transfer, and retain a recovery path for interrupted updates.
- Physical acceptance remains with the product owner after the desktop tool
  and its file-safety behavior are implemented.

## Readiness at Phase 4.5 closeout

The handheld-side contracts needed to begin Phase 5 are recorded: validated
media and artwork layouts, stable ROM-root-relative references,
`experience.conf` V5, shuffle-only playlist options V2, the per-playlist
listening-session checkpoint, identity/name/theme provisioning formats, and
the narrow offline PIN-reset procedure. The accepted Blue reference uses the
stock Linux kernel and the checksummed regulator-ownership Linux DTB
correction; the Media Manager must not manage boot firmware. Preserve all
existing content and device settings during synchronization. Desktop
implementation, import and transfer safety, and Phase 5 automated and physical
acceptance remain future work. This handoff marks Phase 5 ready for planning,
not authorized or started.
