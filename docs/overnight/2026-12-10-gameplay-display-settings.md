# Display Scaling Standardization — December 10, 2026

## Shared Fit and Stretch behavior

Parent Mode exposes only **Fit** and **Stretch** for Games, Movies, and TV
Shows. Fit maximizes the content inside the available display area while
preserving its intended proportions. Stretch fills all 720×720 pixels without
cropping content.

Games retain independent Bezel On/Off, screen effect, Game Boy palette, and
Arcade orientation settings. When a bezel is enabled, its manifest viewport
overrides Fit/Stretch for rendering. The saved Fit/Stretch preference remains
unchanged, and the scaling row is disabled until the bezel is turned off.
Bezel artwork and viewport geometry are loaded through
`design/kiddos-bezels/viewports.json`; the shared viewport resolver serves both
the RetroArch launcher and Parent Mode preview. The accepted RetroArch viewport
bias remains in effect.

Movies and TV Shows use the same display-scaling resolver and MPV properties,
with separate persisted values in
`/storage/.config/kiddos/media-display-profiles.conf`. Both default to Fit.
Their Parent Mode entries update their own value without affecting the other
category. MPV starts using that category's saved mode; the video presentation
button switches between Fit and Stretch using the same property mapping. Movie
watch-later timestamps and TV episode progress continue through their existing
storage paths.

Game preferences remain in the existing profile format for rollback
compatibility. Obsolete integer values map to Fit and are rewritten during
profile migration. Fit and Stretch serialize using the existing `maximum-fit`
and `fill-square` storage tokens so the known rollback executable can read the
profile. Screen effects, palette, bezel, orientation, and progress data are not
changed by this migration.

## Validation

Focused tests cover Game profile migration, manifest viewport resolution,
RetroArch launch settings, independent movie/TV profile persistence, Parent
Mode settings, MPV launch arguments, and Fit/Stretch video presentation
switching. Preview output is rendered using the production Parent Mode and
overlay renderers; it is stored outside Git in
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/home-header-previews/` and
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/video-overlay-previews/`.

The Parent Mode preview set contains 216 actual 720×720 images: 27
representative screens in all eight themes, including both Game scaling modes,
both Movies modes, both TV Shows modes, bezel overrides, screen effects,
palettes, and Arcade orientations. Movie and TV overlay previews cover both
scaling modes across all eight themes.

## Blue deployment and rollback

Persistent runtime generation `20261210-154140-121860` is active on Blue.
Installed UI SHA-256:

`99b29ec7f549e442cd507c9b34cdace8e87cd80def6a412e001bd12c67761b89`

Rollback executable:
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-154140-121860`

Rollback runtime manifest:
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-154140-121860`

The update preserved the hardware-service hash and the existing Game profiles.
Their predeployment copy is outside Git at
`~/Projects/Retro-Pixel-Pocket/Build-Workspace/build/deploy-checkpoints/game-display-profiles.pre-fit-stretch-20261210.conf`
with SHA-256 `7c8a33ccdd405ef613a00d3ae1c02524dd1fffd4857760699df8757bfb7550e5`.
No Movies/TV scaling file existed before deployment, so both retain the Fit
default until separately changed in Parent Mode.

The persistent updater activated 14 authorized runtime files. The first
integrity service run reported one recovery; an immediate manual verification
reported 24 factory files checked, 14 authorized updates, and zero recovery.
Home, integrity, hardware, ConnMan, SSH, journal storage, and both storage
mounts are healthy. The device UI hash matches the build. Host free space is
36 GiB. No image build, SD-card write, or reboot was performed.

The owner reports that the standardized Fit/Stretch behavior works on Blue.
Physical acceptance for this display-scaling iteration is recorded as passed.
