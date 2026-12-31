# Pass 10 runtime architecture and inventory

## Before

The image builder created the KiddOS executable, hardware service, Wi-Fi
helper, Game Boy core and UI artwork on GAMES. The systemd units launched the
UI and hardware service from `/storage/roms/.kiddos`. The builder then copied
the same managed files into SYSTEM under
`/usr/share/kiddos-release/runtime/roms`; the integrity service used that
SYSTEM tree as its factory source to verify and repair writable GAMES files.
The read/write split also made the incremental developer deployer easy to
implement, because it could replace the frontend and artwork without
rebuilding SYSTEM. A previous packaging defect showed the risk of having two
active copies: the UI update payload and the SYSTEM copy could diverge.

Pass 10 moves the default execution path to SYSTEM and keeps authorized UI
development updates explicit. The compiled frontend, hardware service,
Wi-Fi helper and application artwork each have one default installed copy.
The GAMES `.kiddos` directory remains empty as a compatibility marker for
Media Manager. The OS update package no longer carries another `runtime/`
copy of files already inside SYSTEM.

## Pass 10 runtime inventory

The new inventory is SYSTEM format version 2. `path` is the old logical name
used by the authorized UI override protocol; `system_path` is the single
factory source. Every row is checked by SHA-256, byte size and file mode
before the hardware service and Home may run.

| Legacy logical path | SYSTEM path | Classification | Runtime use |
|---|---|---|---|
| `.kiddos/kiddos-ui` | `/usr/bin/kiddos-ui` | Immutable OS executable | Home and all app screens |
| `.kiddos/kiddos-ui-launch` | `/usr/libexec/kiddos-ui-launch` | Immutable OS launcher | Selects the verified authorized UI override or the SYSTEM frontend |
| `.kiddos/retropixel-server` | `/usr/libexec/kiddos/retropixel-server` | Immutable OS executable | Hardware policy service |
| `.kiddos/wifi_helper.py` | `/usr/libexec/kiddos/wifi-helper` | Immutable OS helper | Parent Center Wi-Fi scan, connect and forget actions |
| `.kiddos/cores/gambatte_libretro.so` | `/usr/lib/libretro/gambatte_libretro.so` | Shared game library | Factory Gambatte fallback; a user-installed `/storage/cores` version remains preferred by the launcher |
| `.kiddos/libkiddos-system-overlay.so` | `/usr/lib/kiddos/libkiddos-system-overlay.so` | Immutable shared library | RetroArch `LD_PRELOAD` hook for themed volume and brightness cards during gameplay |
| `.kiddos-ui-assets/LICENSE` | `/usr/share/kiddos/ui-assets/LICENSE` | Immutable system asset | Tabler icon license |
| `.kiddos-ui-assets/arrows-move.png` | `/usr/share/kiddos/ui-assets/arrows-move.png` | Immutable system asset | Controller and media overlay icon |
| `.kiddos-ui-assets/circle-letter-a.png` | `/usr/share/kiddos/ui-assets/circle-letter-a.png` | Immutable system asset | Controller selection icon |
| `.kiddos-ui-assets/games.png` | `/usr/share/kiddos/ui-assets/games.png` | Immutable system asset | Home and Parent Center |
| `.kiddos-ui-assets/kiddos-home-badge.png` | `/usr/share/kiddos/ui-assets/kiddos-home-badge.png` | Immutable system asset | Home branding |
| `.kiddos-ui-assets/lock.png` | `/usr/share/kiddos/ui-assets/lock.png` | Immutable system asset | Parent Center |
| `.kiddos-ui-assets/lucide-icons-LICENSE.txt` | `/usr/share/kiddos/ui-assets/lucide-icons-LICENSE.txt` | Immutable system asset | Lucide icon license |
| `.kiddos-ui-assets/movies.png` | `/usr/share/kiddos/ui-assets/movies.png` | Immutable system asset | Home and Parent Center |
| `.kiddos-ui-assets/music.png` | `/usr/share/kiddos/ui-assets/music.png` | Immutable system asset | Home and Parent Center |
| `.kiddos-ui-assets/platform-icons.png` | `/usr/share/kiddos/ui-assets/platform-icons.png` | Immutable system asset | Game catalog |
| `.kiddos-ui-assets/retro-kiddos-emblem.png` | `/usr/share/kiddos/ui-assets/retro-kiddos-emblem.png` | Immutable system asset | KiddOS branding resource |
| `.kiddos-ui-assets/settings.png` | `/usr/share/kiddos/ui-assets/settings.png` | Immutable system asset | Parent Center |
| `.kiddos-ui-assets/tv-shows.png` | `/usr/share/kiddos/ui-assets/tv-shows.png` | Immutable system asset | Home and Parent Center |

The runtime inventory does not contain mutable user configuration, saves,
playback progress or user media. The system's SDL, SDL_image, SDL_ttf, EGL,
Mali and C library dependencies remain vendor SYSTEM libraries, not files
copied to GAMES by KiddOS. The runtime inventory verifies the components
KiddOS previously mirrored to GAMES. The game-control overlay hook depends
only on SYSTEM's `libc.so.6` and resolves EGL/GLES symbols from RetroArch at
runtime. The OS update verifies the full SYSTEM payload as a unit.

## Persistent-data classification

| Data | Location | Classification and handling |
|---|---|---|
| Wi-Fi preference and saved ConnMan credentials | STORAGE | Mutable settings; existing paths and on-demand startup are unchanged |
| Parental PIN, slots, experience, audio, brightness and timezone | STORAGE | Mutable user configuration; existing paths are unchanged |
| Game saves, states, resume points and playback progress | STORAGE | Persistent application state; not included in Pass 10 update payload |
| User-added RetroArch cores and controller profiles | STORAGE | Mutable user data; existing `/storage/cores` and controller paths are unchanged; fresh cards no longer receive a duplicate factory Gambatte there |
| ROMs and game-specific metadata | GAMES | User media and metadata; no migration or deletion |
| Movies, TV shows, music and audiobooks | GAMES | User media; no migration or deletion |
| User-provided artwork | GAMES | Media artwork associated with user media; no migration or deletion |
| Factory UI artwork and icons | SYSTEM | Immutable system assets; update with the OS package |
| Persistent boot, Wi-Fi and integrity diagnostics | STORAGE | Root-owned persistent recovery/diagnostic data; unchanged |
| Offline network recovery tools | SYSTEM | Immutable recovery resources; the explicit RETROPIXEL marker remains available |

Cabin Bold remains at its established STORAGE configuration path and is not
migrated in Pass 10. This keeps any existing user-selected font intact.

## Runtime dependencies and update behavior

`kiddos-home.service` requires GAMES for catalogs and user media, but starts
`/usr/libexec/kiddos-ui-launch` from SYSTEM. The launcher executes
`/usr/bin/kiddos-ui` by default. If the integrity service validates an
authorized update generation, it writes the allowed UI and asset override
paths to a root-owned file in `/run`; the launcher/UI may then use those
specific checked files. Invalid or incomplete generations are ignored and
the SYSTEM frontend/artwork remain the fallback.

`kiddos-hardware.service` starts
`/usr/libexec/kiddos/retropixel-server --apply` after mandatory integrity and
udev. It no longer waits for GAMES. Wi-Fi calls use the SYSTEM helper. Game
launching still searches user cores on STORAGE first and vendor cores in
SYSTEM second. Parent Center, Wi-Fi, games, media playback, controller code,
settings and saves keep their previous interfaces.

Pass 10 package format v3 includes the accepted boot payloads and SYSTEM but
omits duplicate runtime files. Its embedded migration allowlist records exact
Pass 8 and Pass 9 file versions. The guarded installer first stages and
checksums the package on the host, backs up STORAGE, and removes a legacy
GAMES file only when its path, mode, size and SHA-256 match an allowlisted
release. Unknown, modified or symlinked files are preserved. The new unit
paths cannot select those leftovers. Rollback through a retained Pass 8 v2
bundle reinstalls that bundle's runtime payloads per file; unrelated GAMES
files remain untouched.

## Pass 10.1 game-control overlay correction

Pass 10 kept `GameLauncher.cpp`'s hook lookup at
`/storage/roms/.kiddos/libkiddos-system-overlay.so`, while fresh GAMES trees
and v3 updates no longer carried that experimental shared object. When the
hook was absent, `GameControlCardSession` did not set `KIDDOS_CONTROL_CARD` or
add the library to RetroArch's `LD_PRELOAD`; hardware events and the plain
RetroArch `SHOW_MSG` fallback remained independent of that themed rendering.

Pass 10.1 installed the hook at
`/usr/lib/kiddos/libkiddos-system-overlay.so`, added it to the immutable
runtime inventory, and changed the lookup to that absolute SYSTEM path. That
path change alone was incomplete: `GameControlCardSession` still required an
enable marker before preparing the child environment. Only the old
`KIDDOS_TEST_GAME_OVERLAY=1` builder path created the legacy GAMES marker, so
normal Pass 10 builds could carry the hook and still launch RetroArch without
`LD_PRELOAD` or `KIDDOS_CONTROL_CARD`.

Pass 10.2 enables injection whenever the SYSTEM hook is readable; there is no
enable or disable marker gate. The old test-only build flag and GAMES
activation marker are removed and any stale marker files are ignored. The session
logs its activation decision, child environment setup, library path and IPC
card path. On the first control-card event, the parent checks RetroArch's
`/proc/<pid>/maps`; if the hook did not load, it logs the reason and uses the
native RetroArch message fallback. Existing card dimensions, placement,
duration and theme palette are unchanged. Hold Select remains on its generated
RetroArch overlay; movie and TV cards continue through MPV overlay IPC; music
and Home/Parent Center controls keep their existing rendering paths.

The SYSTEM UI launcher and authorized UI override path both use `exec` without
clearing the environment. The overlay variables are set only in the forked
game child immediately before `execv`, so they do not leak into Home or other
applications and do not depend on an environment file or experimental build
flag.

The v3 update still carries no `runtime/` executable payload. It removes an
old GAMES hook only when bytes, size and mode match the recorded Pass 8
themed-overlay build. Modified or unknown files remain and cannot override
the SYSTEM path. Previously published Pass 10 v3 bundles without the hook
remain accepted for rollback compatibility.

## Integrity and recovery limits

The new boot verifier fully hashes all 19 managed SYSTEM runtime files at
startup. It checks file type, path, mode, size and SHA-256 and rejects
same-size corruption. It does not use a metadata-only stamp. A damaged
authorized override falls back to the SYSTEM factory version. A damaged
mandatory SYSTEM file blocks hardware/Home startup and persists a diagnostic;
the safe recovery is to apply a verified Pass 10 update or the retained Pass
8 rollback ZIP from a host.

SquashFS is read-only but does not provide cryptographic image authenticity
or block-level hashes. The update bundle uses SHA-256 for package/payload
coherence and verifies card readback. The inventory adds runtime corruption
detection; it is not a signature or a secure-boot trust root. The existing
kernel and bootloader remain pinned and unchanged.

## Performance expectations and validation

Before Pass 10, Green reported runtime integrity at 2.231 s and Home at
10.010 s from kernel startup. The service no longer waits for GAMES, and
normal startup no longer creates or repairs duplicate runtime files there.
Those are structural changes; they do not establish a timing improvement.
The direct SYSTEM files are on the same SD card and require full SHA-256
verification. SquashFS decompression may also offset saved GAMES reads. A new
Green cold-boot trace is required to measure the result. KMSDRM selection,
SDL startup and the first Home draw are unchanged in this pass.
