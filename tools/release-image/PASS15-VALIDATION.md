# KiddOS Pass 15 — corrected regression candidate

## Findings from Green

Green was checked read-only over SSH and its hostname was verified as
`kiddos-4e7b1e02`.

**Gameplay overlays:** the production launcher was configured for the SYSTEM
overlay library, but `GameLauncher` treated the first missing
`/proc/<RetroArch-pid>/maps` result as final. The new pre-game audio handshake
also sent `sendAudioState()` to the UI control socket before RetroArch had
finished its dynamic-library startup. That queued control event made the
one-shot map check run too early. The process journal showed the failed map
check before RetroArch startup, followed by the hardware service's successful
audio preparation. The corrected candidate removes only the unnecessary
audio-state event, retains the bounded verified-volume handshake, and polls
the map every 50 ms for up to three seconds before taking the existing
RetroArch fallback.

**Wi-Fi:** the logged game handoff target was `on`, STORAGE preference was
`wifi-enabled=1`, and ConnMan reported `Powered=True`. No `connmanctl disable
wifi` command or networking service stop was logged. At the DRM transition,
the kernel reported USB 0bda:8179 disconnect, Realtek `SurpriseRemoved`, then
device re-enumeration roughly one second later. ConnMan re-associated and
obtained DHCP afterward. The panel driver powered down at the same timestamp.
This is a real USB device interruption and network connection loss; the
hardware/kernel cause is not established. The device reports USB
`power/control=on`, while its host reports `auto`, but that alone does not
prove runtime PM caused the drop. Green was not modified to test it.

The source also had two media-return behaviors to remove: it could replay a
captured target with an enable/disable command, and it could drop the scan
deferral on a disconnected observation, launching a scan and saved-network
connection helper. The corrected candidate observes ConnMan only after media,
does not replay radio power commands, and keeps UI scan/retry work deferred
until Parent Center Wi-Fi Settings is explicitly opened. It logs actual radio,
ConnMan and supplicant state without credentials. This prevents stale UI
intent from changing radio state; it does **not** claim to prevent the
kernel-reported USB disconnect.

## Regression results

- ARM64 production `kiddos-ui` build: pass.
- ARM64 `retropixel-server` build: pass.
- Wi-Fi media handoff and early audio preparation tests: pass.
- Overlay load tracker: late map becomes loaded; genuinely missing map reaches
  bounded fallback: pass.
- Production overlay process test: SYSTEM preload path, inherited preload,
  themed IPC and no experimental activation marker: pass.
- Hardware-service policy suite: pass.
- Game launch profile and Hold Select tests: pass.
- OS bundle, updater and installer tests: 18 pass.
- `systemd-analyze verify` against assembled SYSTEM: pass; no ordering cycle
  or deleted startup job.
- Bundle payload checksums, sizes, runtime/UI coherence and ZIP contents: pass.
- Kernel, DTB, boot configurations and logo payload compare byte-for-byte
  with the preserved Pass 14 ZIP; `loglevel=4` remains in the accepted DTB
  boot configuration.

## Physical validation on Green

The owner reports that this corrected Pass 15 bundle was physically
validated on Green: gameplay volume/brightness overlays work, Select hold
works, the current audio policy is applied before game audio, and the other
tested functionality passed. The Realtek USB Wi-Fi interruption remains
present and acknowledged. No cold-boot count, boot timing series, or detailed
media-by-media Wi-Fi continuity results were supplied, so this milestone does
not claim them.

The USB/DRM interruption still needs root-cause work and may require a
separate kernel, DTB, firmware, or hardware-power investigation. Its
automatic ConnMan recovery must not be presented as a fix for the bus event.

## Performance and scope

No boot optimization was attempted. No startup unit, dependency, kernel,
initramfs, DTB, boot argument or boot branding changed. The measured six-boot
Pass 13/14 Home baseline remains **9.775 s median** (9.627–9.890 s). There is
no new performance measurement for this candidate.

## Update bundle

Corrected update ZIP:

`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip`

Candidate SHA-256:

`56364ebaddabcac171857a712267089c86a6b550bdacaf2f7bafb8210aea58fe`

SYSTEM SHA-256: `c19430edd3a996c6ebe28c8be09bb05b357204f3572e9b39a913ff62463b3375`

Compiled UI, embedded UI and inventory UI SHA-256:
`17c02c29fac216ffdc34411d26495eba81651c644b13f70ffb9a2b93f81cb564`

Runtime inventory SHA-256:
`efa4f8d7e54ed54742985f1c9397be71b045deb452b0f663c256c8835d0dbce4`

Pass 14 rollback ZIP remains unchanged at
`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass14-wifi-gameplay-green/kiddos-os-update.zip`
with SHA-256
`4556fa9e71e51774449c25d40de9fec0516c5767f4d1db35220f0527319016d6`.
The previously built Pass 15 candidate is archived under
`build/intermediate-non-release/pass15-before-overlay-wifi-regression-fix-20261231.zip`
with SHA-256 `7bc56df49d5f71118212588dd68669dc4d46757d64df5e06785eeaa33e58a25d`.

Install the candidate from Linux after confirming the target card is Green and
that its RETROPIXEL, STORAGE and GAMES partitions are present:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip
```

Rollback using the preserved Pass 14 package:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass14-wifi-gameplay-green/kiddos-os-update.zip
```

## Physical validation checklist

The Pass 15 gameplay/audio validation is complete as reported above. The
remaining physical validation is isolated to Wi-Fi: observe the USB NIC and
ConnMan state through a game, movie and TV transition, with radio both on and
off. If the USB NIC disconnect repeats, capture the kernel and ConnMan
journal. Do not treat automatic reconnection as proof that the underlying USB
interruption is fixed.
