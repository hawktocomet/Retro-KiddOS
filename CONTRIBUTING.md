# Contributing to Retro KiddOS

## Project mission

Retro KiddOS turns the FunnyPlaying Retro Pixel Pocket into a simple,
child-friendly, offline single-player entertainment handheld for games,
movies, music, and TV shows—with zero Wi-Fi dependency during normal use.
Children should be able to pick and enjoy their media with minimal adult
help at home or while traveling.

See [docs/CURRENT-PRODUCT-DIRECTION-2026-11-30.md](docs/CURRENT-PRODUCT-DIRECTION-2026-11-30.md)
for the active product direction and scope.

## Ownership and scope

Retro KiddOS owns the complete device experience in this repository:

- The SDL2 handheld frontend (`device/working-ui/`), navigation, and Parent Center.
- The native ARM64 hardware service (`device/hardware-service/`).
- Content discovery, artwork rules, and per-category playback settings.
- Reproducible 8 GB owned-boot SD card image builds (`tools/release-image/`).

## Guiding principle

> Every hour we spend developing should make it easier for kids to enjoy the
> handheld independently. If a change does not improve the children's or
> parent's experience, question whether it needs to be built.

## Development principles

- Prioritize changes that make the device simpler and more reliable for kids.
- Prefer small, reviewable changes backed by host tests and device checks.
- Validate gameplay, media playback, and hardware controls on actual hardware.
- Preserve existing game files, media, and save states on `GAMES` and `STORAGE`.
- Document all build prerequisites; never rely on private archives or hidden state.
- Avoid speculative abstractions or features without a concrete user need.

## Before submitting changes

- Run the relevant host test suites under `device/working-ui/tests/`, `device/shared/tests/`, and `device/hardware-service/`.
- Build the ARM64 binaries and image with `./tools/release-image/build.sh` when touching device or packaging code.
- Verify the affected workflows on actual hardware.
- Update the living documentation in `docs/` when behavior or contracts change.

## License

The project is licensed under the GNU General Public License v3.0 or later.
See `LICENSE`.
