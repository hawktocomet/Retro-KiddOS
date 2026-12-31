# Pass 16 physical qualification record

Pass 16 is a physically tested performance experiment. It is not a stable
release and its startup changes are not the Pass 17 development baseline.
Pass 17 starts from the validated Pass 15 source tree.

## Preserved source and artifacts

- Pass 16 candidate commit: `23bb68c` (`pass16-physical-experiment` tag).
- Pass 16 source is retained in Git history. Commit `1f56456` reverts the
  candidate so the current source tree matches validated Pass 15 commit
  `e1fa3cb` before Pass 17 changes.
- Pass 16 update ZIP:
  `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/kiddos-os-update.zip`
- Pass 16 recovery ZIP SHA-256:
  `2b4dc4dd5c269f33816dca97e563fd81071a0a311e2206e977e74a8c40aca5dc`
- Pass 15 validated rollback ZIP:
  `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip`
- Pass 15 rollback ZIP SHA-256:
  `56364ebaddabcac171857a712267089c86a6b550bdacaf2f7bafb8210aea58fe`
- Sanitized Pass 16 handoff/reconnect journal:
  `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/physical-qualification/pass16-handoff-and-reconnect.log`
- Journal SHA-256:
  `c6d561f1527c1efaefbacb363c337ca97d0e7cd0621944cd148331802ac64798`

## Five physical cold boots

The owner confirmed a full power cycle and interactive Home on each of these
five boots. Timings are kernel-relative. The Home value is the first Home
frame marker, followed by the owner's confirmation that Home was interactive.

| Boot | Kernel/initramfs | Userspace | systemd completion | Interactive Home |
|---:|---:|---:|---:|---:|
| 1 | 3.621 s | 5.049 s | 8.670 s | 9.887 s |
| 2 | 3.604 s | 5.543 s | 9.148 s | 10.101 s |
| 3 | 3.595 s | 5.139 s | 8.734 s | 9.843 s |
| 4 | 3.596 s | 5.103 s | 8.700 s | 9.753 s |
| 5 | 3.596 s | 5.190 s | 8.786 s | 9.912 s |

| Phase | Minimum | Median | Maximum | Range |
|---|---:|---:|---:|---:|
| Kernel/initramfs | 3.595 s | 3.596 s | 3.621 s | 26 ms |
| Userspace | 5.049 s | 5.139 s | 5.543 s | 494 ms |
| systemd completion | 8.670 s | 8.734 s | 9.148 s | 478 ms |
| Interactive Home | 9.753 s | 9.887 s | 10.101 s | 348 ms |

The validated Pass 15 baseline was six physical cold boots with a 9.775 s
median (9.627–9.890 s). Pass 16 is 112 ms slower by median, with overlapping
ranges. It produced no measurable improvement. The Home timing is distinct
from systemd completion; neither value is power-on-to-Home wall time.

After the five boots, Green completed another orderly shutdown and power-on.
The Home marker was 9.962 s (kernel 3.584 s, userspace 5.319 s, systemd
completion 8.904 s). The owner confirmed the correct KiddOS shutdown logo,
interactive Home, Connected Wi-Fi, and working SSH.

## Functional observations

- The owner reported game startup volume, volume/brightness overlays,
  Hold-Select exit, save/resume, Music and audiobook playback, and movie
  playback/return passed their checks.
- No TV-show content was present, so TV playback was not exercised.
- Turning Wi-Fi off remained Off through a game. Enabling it after the USB
  interruption did not complete a same-session connection; Parent Center
  displayed `Network Request Failed - RETRY`, but the owner could not find a
  retry action. A later shutdown/power-on restored Connected Wi-Fi and SSH.
- This is evidence of a recovery usability failure after a USB disconnect,
  separate from the display-handoff bus interruption. The ConnMan state was
  queried during some early boots using a D-Bus client; those snapshots may
  have activated on-demand services and are not evidence of the default
  marker-free Wi-Fi state.

## Pass 17 disposition

The Pass 16 source is retained and tagged for experiment/recovery reference,
but its startup changes have been reverted from the active tree. Pass 15 is
the working baseline. The captured Pass 16 USB/display trace and its source
are retained as evidence for the wireless reliability investigation.
