# Gameplay Render Corrections — 2026-12-10

## Status

Blue's owner physically accepted both corrections after testing:

- Game Boy gameplay now fills the approved bezel opening.
- Select-hold feedback cancels and restarts correctly; the two-second hold still returns to Home.

Deployment used the authorized persistent runtime update protocol. No image was rebuilt or flashed, and no kernel, DTB, GPIO, Wi-Fi, media, configuration, or saved-progress data was modified.

## Game Boy bezel alignment

The approved opening from `design/kiddos-bezels/viewports.json` is `x=0, y=36, width=720, height=648`. The approved artwork was not changed.

The previous runtime profile supplied that custom viewport but inherited RetroArch's vertical viewport bias of `0.5`. On Blue's RetroArch 1.20.0-UNKNOWN GL renderer, that placed the 720×648 viewport at `y=0..647`; the lower 36 rows of the approved opening (`y=648..683`) were unused. Changing aspect ratio alone could not move the viewport.

The generated profile now sets `video_viewport_bias_x = 1.0` and `video_viewport_bias_y = 1.0` only when a valid bezel viewport is active. This moved the rendered viewport to `y=36..683`, with the bottom bezel beginning at `y=684`. A target framebuffer capture with edge markers showed the top marker at rows 36–71 and bottom marker at rows 648–683. A second capture used the installed Bubble Bobble ROM, approved shader and bezel; the game boot/title frame remained inside the same opening. The owner then confirmed actual gameplay alignment physically.

Diagnostic screenshots were generated under the local
`docs/overnight/evidence/2026-12-10-gameplay-render/` directory. They contain
gameplay imagery and remain host-local rather than part of the Git/release
payload. The measured framebuffer bounds and the owner's physical acceptance
are recorded above.

The target-only Bubble Bobble probe disabled automatic state loading and saving, wrote save paths under `/tmp`, muted audio, and returned KiddOS Home to the foreground.

## Select-hold overlay

The hold policy activates the overlay after 300 ms and keeps the Home threshold at 2000 ms from the initial Select press. A release clears the logical timer immediately. The next hold starts with a fresh timer.

The prior display update cadence sent relative `OVERLAY_NEXT` commands every 20 ms and advanced the local page counter when bytes were written. Blue's RetroArch can coalesce those commands before rendering them, leaving the visible overlay page out of sync with the local state. A target probe showed a burst of nine commands changed only one rendered page.

The runtime now paces overlay changes at 50 ms, the interval verified on Blue's actual framebuffer. The page sequence is hidden, 0–100% in 10% steps, then hidden. A new hold does not display progress until the canceled sequence returns to the hidden page. Target captures showed all pages in order, the return to the hidden page, and a fresh 0% page on the next hold. The owner physically verified early release, repeat attempts, and the two-second exit.

The existing RetroArch interface exposes a forward-only cyclic `OVERLAY_NEXT` operation for this runtime. Therefore clearing from the first visible page can take up to eleven page transitions (550 ms at the verified cadence); the page moves around the ring before it disappears. This is the bounded behavior the owner physically accepted. Replacing it with an immediate arbitrary-page reset would require an absolute overlay-page control or a different renderer.

The corresponding target-rendered Select-hold pages are retained in that
host-local evidence directory and are excluded from source control.

## Validation and deployment

Focused checks passed:

- `bash device/working-ui/tests/run-select-hold-policy-tests.sh`
- `bash device/working-ui/tests/run-game-launch-profile-tests.sh`
- `bash device/working-ui/tests/run-select-hold-overlay-render-test.sh ...` — rendered 108 720×720 frames across the existing themes.
- ARM64 cross-build via `device/working-ui/build-kiddos-ui.sh`.
- Actual Blue RetroArch framebuffer captures for viewport and overlay page behavior.

Deployment generation: `20261210-143924-114714`

- UI SHA-256: `b1e00bbe66d393f10ef6b9b89869af79d38998887d4515c67fbc6fd4a882ea0e`
- Rollback executable: `/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-143924-114714`
- Rollback manifest: `/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-143924-114714`
- Integrity service verified 24 factory runtime files and 14 authorized update files.
- Home, runtime integrity, hardware controls, ConnMan, SSH, and storage were active after deployment; Blue was left on KiddOS Home.
- Host free space after the work: 36 GiB.

No source commit was created; the repository already had unrelated working changes, and release-worktree instructions require explicit authorization before committing.
