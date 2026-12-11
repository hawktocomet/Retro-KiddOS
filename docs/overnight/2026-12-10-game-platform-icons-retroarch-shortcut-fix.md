# Game Platform Icons and RetroArch Shortcut Audit

> Artwork note: this report describes the earlier interim monochrome badge
> artwork at generation `20261210-170919-127553`. It is superseded for artwork
> by `2026-12-10-approved-visual-assets-integration.md`, which records the
> owner-approved full-color atlas and current deployment. The RetroArch
> shortcut findings and fixes remain applicable.

## Findings

Blue runs RetroArch 1.20.0. Its installed `GO-Super Gamepad.cfg` mapped the
physical face-button IDs as A=1, B=0, X=2 and Y=3, but it also inherited native
RetroArch actions on those same IDs: `input_menu_toggle_btn=2` opened the menu
with X, `input_pause_toggle_btn=1` paused with A, and Y, Start, Select and
shoulder buttons retained FPS, exit, hotkey, save/load, slot and rewind
bindings. The base RetroArch configuration also retained keyboard shortcut
bindings and the Start+Select menu-combo default.

Before this correction, KiddOS generated a temporary controller autoconfig
that cleared only the hotkey modifier, exit, and pause bindings. It copied the
other installed controller shortcuts unchanged. The GB/GBC profile disabled
some menu shortcuts but did not sanitize the controller autoconfig layer,
which RetroArch loaded alongside the appended profile. This is why X still
opened the native menu during normal KiddOS gameplay.

The source tree had no console/platform badge assets to reuse. It had only the
four Home category icons and unrelated controller/settings icons.

## Changes

- Added a single RetroArch 1.20 hotkey policy covering 41 native actions and
  their keyboard, axis, button and mouse-button bindings. The game-launch
  append config now sets these to `nul` and disables the menu combo.
- The temporary controller autoconfig sanitizer now removes every inherited
  native shortcut and rewrites each one as disabled. It preserves ordinary
  A/B/X/Y, D-pad, Select and Start controller bindings.
- Factory defaults apply the same complete shortcut policy to the installed
  GO-Super controller autoconfig and validate its normal gameplay mappings.
  GB/GBC KiddOS profiles also carry the complete disabled shortcut set.
- KiddOS Game Assistance remains controlled by KiddOS's selected cheat file
  and `apply_cheats_after_load`; automatic save/resume remains controlled by
  its existing savestate settings. Neither depends on RetroArch's native
  shortcut buttons.
- Added a transparent monochrome platform sprite sheet and draw its matching
  icon in a top-right badge using each game's canonical platform metadata.
  The badge geometry, radius, padding and theme background match the existing
  bottom-right category icon. The category icon and original artwork remain
  unchanged. All nine registered platform values map to an icon; Master
  System remains unsupported.
- Added the platform icon sheet to release and private development runtime
  packaging and the persistent authorized Blue deployment manifest.

## Validation

Focused coverage passes for the generated RetroArch launch profile, the
installed-controller sanitizer, factory autoconfig/default validation,
gameplay button preservation, platform metadata mapping, icon badge geometry,
asset packaging and the persistent runtime deployment script.

Eight actual 720×720 previews use the production artwork-grid renderer, the
new platform icon sheet, and local development-library covers for Game Boy,
Game Boy Color, Game Boy Advance and NES. They are stored outside Git at:

`Build-Workspace/build/game-platform-icon-previews/`

Cross-compilation completed successfully before deployment.

## Blue deployment and verification

Deployed to Blue on 2026-12-10 through the authorized persistent runtime update
protocol. Active generation:

`20261210-170919-127553`

Installed checksums:

- KiddOS UI: `11c95a92a2b9ac5d88c7f7c7db573eb247a3749c8d9037db3fe5cf5efe00c3f7`
- Platform icon sheet: `2e641c9b78b8499fe1da1986d5e8e68f6c2a03532ec9f4e8c7724571963e351c`
- Hardware service remained unchanged: `b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24`

The deployment retained the previous UI at
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-170919-127553` and
the previous active manifest at
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-170919-127553`.
The platform icon sheet was absent before deployment; the deployment's
transactional rollback records that asset as `ABSENT`.

Runtime integrity reported 24 verified factory files, 15 authorized update
files and two recovered files. Those two expected recoveries were the changed
UI executable and the newly added platform icon sheet. Home, runtime integrity,
hardware, journal storage, ConnMan and SSH were active afterward. Both storage
mounts remained present, and no RetroArch process was running. Blue was left in
Home.

The imported test library and user data were left untouched. The Wi-Fi,
experience and game-slot preference checksums match the pre-deployment
baseline. The five recorded automatic save-state files and their screenshot
files also match their pre-deployment SHA-256 values, including Bubble Bobble.

For a rollback, restore the previous authorized manifest and let the integrity
service repair the previous executable, then restart Home:

```sh
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261210-170919-127553
systemctl restart kiddos-runtime-integrity.service
rm -f /storage/roms/.kiddos-ui-assets/platform-icons.png
systemctl restart kiddos-home.service
```

The old manifest will select the previous runtime generation; the retained
executable copy is available for manual recovery if integrity repair fails.
This deployment was not committed. The supplied platform badge artwork was
later physically accepted as part of the approved visual asset integration.
Physical confirmation of RetroArch native shortcut suppression is not recorded
here and remains part of the outstanding gameplay input acceptance.
