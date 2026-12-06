# KiddOS Phase 4 handoff

**Prepared:** December 5, 2026
**Worktree:** `KiddOS-release-christmas-2026`
**Branch:** `release/christmas-2026`
**Status:** Phase 3 core functionality is physically accepted on Blue for
Choose & Play, Reset Resume Point, and music. Phase 4 implementation has not
started. This handoff records the approved Phase 4 scope, accepted device and
Git baselines, open Phase 3 items, and release constraints for a fresh Codex
session.

## Baselines to preserve

- **Git baseline:**
  `7090c5326c6d448cb45f28298f8f863ee93870ce` — `Document verified Phase 3
  reset correction`. This is the implementation baseline before this
  documentation-only closeout commit.
- **Blue accepted KiddOS UI:** SHA-256
  `d78923c76153a9c92574f3df17f62c1d85731c6cef6ece35c46cdda34aaa05d0`.
  This is the verified installed ARM64 build from the December 5 Phase 3
  correction deployment and the build the owner accepted for the core
  behaviors above.
- **Gambatte remap on Blue:** the device-specific remap was restored after the
  correction deployment and verified at SHA-256
  `2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`. It
  preserves Blue's extra P2–P8 mappings; do not replace it with the repository
  remap without a specific requirement and retained backup.
- **Immediate UI rollback:**
  `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-195152-83549`.
  This retains the UI present immediately before the accepted correction
  deployment.
- **Remap backups:** Blue's device-specific copy is retained at
  `/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-round3-followup`;
  the deployer's pre-deployment copy of the repository remap is at
  `/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-deploy-20261205-195152-83549`.
- The last documented post-deployment health check found KiddOS UI, hardware
  service, ConnMan, and SSHD active; UI restart count zero; RetroArch and MPV
  stopped; `/storage` writable with 4.0 GiB free; and no recent storage errors.
  Blue was left at normal KiddOS Home and was not rebooted. See
  [Phase 3 acceptance and handoff](PHASE3-HANDOFF.md) for deployment evidence
  and the retained game-checkpoint preservation details.

## Accepted Phase 3 behavior

The owner physically accepted these behaviors on Blue on December 5, 2026:

- Choose & Play, including the reviewed visual and selection behavior.
- Reset Resume Point: clearing the selected game's current automatic
  checkpoint, resuming normally afterward, and creating/restoring a new
  checkpoint after a later exit.
- Music functionality. Previous/next icon aesthetics are deferred at the
  owner's discretion.

Previously accepted Phase 3 and Phase 2 behavior remains accepted as recorded
in the linked handoffs. Automated tests and passive health checks are not
substitutes for physical acceptance.

## Open items carried into Phase 4

Keep these visible in plans and release status:

1. **Additional console compatibility testing:** representative owner-supplied
   content still needs launch, performance, scale, controls, and per-core save
   validation across supported systems.
2. **Independent TV-season acceptance:** another season still needs separate
   assignment and acceptance, including artwork, resume, episode order and
   advance, L/R controls, and season-end behavior.
3. **Music pocket mode:** deferred; a reliable display-only power path has not
   been established.
4. **Deferred music icon polish:** previous/next icon aesthetics remain at the
   owner's discretion.
5. **Legacy checkpoint migration behavior:** legacy automatic checkpoints
   without KiddOS metadata remain loadable but are protected from automatic
   overwrite. Future migration/management behavior has not been accepted.
6. **Final release integration and endurance testing:** the full Christmas
   qualification gates remain open; see the list below.

## Approved Phase 4 scope

The approved requirements are consolidated in
[Product and Technical Roadmap](PRODUCT-AND-TECHNICAL-ROADMAP.md). Phase 4
covers three related areas:

### Parent Center

- Use spacious vertical settings navigation and make per-game settings
  explicit and discoverable.
- Keep Direct Play and Choose & Play independent for each category. Support
  explicit parental content approval and alphabetical or manual ordering.
- Save configuration automatically and confirm consequential actions.
- Enforce maximum volume and brightness in the hardware service.
- Keep Wi-Fi management parent-only and Wi-Fi off by default in the final
  release; development connectivity remains available during development.
- Retain a four-digit Parent PIN, with recovery through a physical SD-card
  utility.
- Add read-only Device Information and fixed disabled Home tiles for
  unavailable categories.

### Curated game visual styles

- Add a per-system default and optional per-game override, with original
  appearance as the default.
- Candidate styles include LCD grids, CRT scanlines, classic Game Boy green,
  and soft-pixel filters where appropriate.
- Expose only effects physically validated on this hardware. Full-speed
  gameplay takes priority; do not add an unrestricted shader browser.

### Centralized appearance

- Centralize theme definitions and use them across every screen, starting
  from the accepted Home Blue palette.
- Initial themes: Blue, Purple, Green, Pink, Red, Orange, Teal, and Graphite.
- Themes may change backgrounds, panels, selection styling, accents, icons,
  and playback indicators. They do not change artwork, layout, or navigation.
- Apply theme changes immediately and persist them automatically.

Treat these as approved requirements, not evidence that any Phase 4 behavior
has been implemented or physically accepted. Keep Phase 5 Media Manager and
provisioning work separate, as described in the roadmap.

## Christmas release gates

Phase 3 core acceptance does not qualify the Christmas release. These gates
remain open:

- Additional console compatibility, including representative gameplay and
  per-core save behavior.
- Independent acceptance of another TV season.
- Full-length movie endurance and unaltered full-episode TV endurance.
- Final release integration, final storage-integrity review, and release
  regression checks.
- Clean firmware image build and physical boot, when separately authorized.
- First-boot provisioning and unique device identities.
- Wireless fallback/recovery and reboot validation.
- Cold-boot audio persistence.
- Provisioning and acceptance across Blue, Purple, and Green.
- Physical reliability of the bundled Blue SD card remains unproven; replacement
  cards remain planned.

Multiplayer remains excluded from the Christmas runtime. Preserve multiplayer
research and recovery materials without reintroducing multiplayer behavior.
The two unrelated failed Phase 2 TV acceptance supervisor units remain
recorded and were not restarted or investigated.

## Working constraints for the fresh session

- Stay in this Christmas release worktree and preserve the original development
  worktree, all existing changes, multiplayer research, recovery images, stock
  firmware inputs, and generated release candidates.
- Blue is the only development device. Supply its target through the local
  `KIDDOS_DEVICE` environment variable; never record device addresses or
  credentials in source. Leave Purple and Green untouched.
- Do not build a full firmware image, reboot Blue, modify its kernel or
  wireless driver, change the network, or perform physical SD-card operations
  without separate authorization.
- For any authorized deployment, record current file/service state, retain
  rollback, verify SSH, checksum the installed component, and check core
  services and storage health afterward.
- Keep unattended playback silent or hardware-muted. Do not report automated
  evidence as physical acceptance. For ordinary functionality review, provide
  one consolidated owner handoff and leave Blue available at normal KiddOS
  Home.
- Do not merge or publish without authorization. Commit only when explicitly
  requested, and keep commits scoped to reviewed changes.

## Session start

In the fresh session, read `AGENTS.md`, this document,
[`PHASE3-HANDOFF.md`](PHASE3-HANDOFF.md),
[`PHASE2-ACCEPTANCE-2026-12-05.md`](PHASE2-ACCEPTANCE-2026-12-05.md), and the
roadmap. Confirm the Git worktree state and branch before editing. Begin Phase
4 from the baseline above while carrying the open compatibility and release
gates forward; do not treat this handoff as authorization for deployment,
reboot, image building, or physical SD-card work.
