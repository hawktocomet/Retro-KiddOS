# KiddOS Pass 14 Validation

## Scope

Pass 14 carries forward the validated Pass 13 baseline and changes only Wi-Fi UI behavior and the RetroArch gameplay Select-hold overlay. The pinned kernel, DTB, extlinux files, logo, systemd graph, and boot arguments are byte-for-byte unchanged from Pass 13. No Pass 14 boot timing was measured; this is not a boot optimization.

## Fixes

- **Home Wi-Fi label overlap:** moved the glyph left and rendered the compact state in the 17 px footer font. Measured all compact labels against the packaged Cabin Bold font: the widest is `Connecting` at 82 px, within the 100 px reserved status width.
- **Wi-Fi disable latency / false timeout:** ConnMan can publish the requested `Powered` state before `connmanctl` exits. The UI now completes the user request from that actual monitor observation and cancels the lagging CLI wrapper. It also checks state at command completion and starts a fresh ConnMan snapshot if necessary. If a request really fails, the displayed requested state is reset to the observed radio state; unknown state remains `Error`. The existing async operation and bounded fallback remain.
- **Parent Center network list:** each network now uses separate name and detail lines. Both are measured and clipped at UTF-8 codepoint boundaries with an ellipsis inside the row. Row, message, and footer bounds have compile-time/test checks.
- **Password keyboard:** character keys are 56x56 px and action keys 112x62 px. The on-screen BKSP key was removed; B continues to delete the last character and returns when the password is empty. ABC/123 switches preserve the highlighted mode key and password cursor. START selects the correct Connect key.
- **Gameplay Select hold:** the existing RetroArch `OVERLAY_NEXT` ring changes pages relatively and has a 50 ms transition interval; requesting page zero after an early release therefore leaves visible intermediate progress and delays the next attempt. With the already validated SYSTEM preload hook mapped, the launcher now renders the themed hold card through the same atomic IPC used by volume/brightness controls. It publishes 5% fill steps, clears on the first release update, and starts a later attempt at 0%. If the hook is unavailable, the existing RetroArch overlay sequence remains as fallback. Shared Home, Movies, Music, and TV hold behavior was not changed.

## Validation

Passed host checks: ARM64 production UI build (`-Wall -Wextra -Werror`); Wi-Fi service/model and helper tests; Wi-Fi session/UI contract; Wi-Fi list and keyboard geometry/UTF-8 tests; Home header geometry compile; universal Select-hold and gameplay-card reset tests; production game overlay environment/process/runtime tests; game-launch theme contract; gameplay viewport and profile tests; navigation tests; media gamepad and system control overlay tests; Wi-Fi recovery/startup tests; direct SYSTEM runtime payload coherence; v3 bundle, update installer, and install tests.

`systemd-analyze verify` succeeded on the assembled SYSTEM tree with no ordering-cycle or deleted-job diagnostics. The runtime integrity inventory was regenerated and verified against the new executable. The package exporter validated the v3 bundle; every payload size, SHA-256, and mode matched `manifest.json`. The compiled UI, embedded SYSTEM UI, inventory record, and bundle coherence record agree. Kernel, DTB, boot configuration, and branding payloads match Pass 13.

Host layout checks establish text and row bounds. On 2026-12-30, the user reported physical validation on Green: all Pass 14 regressions and Wi-Fi usability issues are resolved. No boot timing, cold-boot count, or per-feature physical test log was supplied, so this milestone records the validation result without adding measurements or finer-grained claims.

## Performance and baseline

Pass 13's six measured cold boots had a 9.775 s median (9.627–9.890 s), kernel-relative to interactive Home. Pass 14 has no new boot measurement and makes no speed claim.

## Package

- ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass14-wifi-gameplay-green/kiddos-os-update.zip`
- SHA-256: `4556fa9e71e51774449c25d40de9fec0516c5767f4d1db35220f0527319016d6`
- Compiled/embedded UI SHA-256: `b483f8fe5c9c02bf4a54fe957c7c3c9903381a7a2e883b0d86dd42da08069c75`
- Preserved Pass 13 recovery ZIP SHA-256: `0f551667bc8b432facb7733770d95e0078a4227eef85e3d926b1e24db2935b2f`

Install from the Arch host after confirming the SD card is `/dev/mmcblk0`:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass14-wifi-gameplay-green/kiddos-os-update.zip
```

Rollback to Pass 13 with the preserved bundle:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass13-wifi-green/kiddos-os-update.zip
```
