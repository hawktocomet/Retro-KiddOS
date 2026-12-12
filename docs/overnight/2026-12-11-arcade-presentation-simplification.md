# Arcade presentation simplification — December 11, 2026

The Christmas UI removes the global Horizontal/Vertical Arcade selector. Parent
Mode keeps only Bezel, Screen Effect, and Screen Scaling. Arcade always uses
the approved horizontal bezel. A legacy vertical preference migrates to the
horizontal V2 value; the user's Fit/Stretch preference, other platform
profiles, palettes, screen effects, and game progress remain independent.
Per-game bezel orientation stays deferred until after Christmas.

## Arcade Fit and Stretch

The horizontal bezel opening remains manifest-defined at native coordinates
`x=0, y=90, w=720, h=540`. RetroArch's Custom Aspect Ratio mode uses that 4:3
opening as the outer viewport. Arcade Fit now generates a temporary GLSL fit
pass per launch. RetroArch 1.20 provides the loaded core's `OriginalAspect`
uniform (including the frontend's active rotation), so the shader centers the
actual landscape or portrait image inside the opening and paints unused space
black. The parent's selected screen effect is chained after this fit pass. Fit
without a bezel continues to use Core Provided aspect. Arcade Stretch keeps the
same manifest opening but disables aspect enforcement so content fills it.
If the selected effect preset cannot be safely chained, launch falls back to
native Core Provided Fit without the bezel rather than stretching content.

Parent Mode uses the same manifest opening and depicts a centered 3:4 portrait
example with black side bars for Arcade Fit. Stretch preview fills the opening.
No bezel artwork or geometry changed.

## Shared-header preview validation

The prior all-theme preview stopped at header context 6, Now Playing. Its
`HOLD TO EXIT` label measured 72 px in a 68 px hint slot, so the validation
failure represented a real four-pixel overflow. The Select-hold glyph already
identifies the control; the concise `HOLD EXIT` label fits without changing the
header layout. The rerun completed and validated all 272 720x720 previews
across 34 screens and all eight themes.

## Verification and deployment

Focused automated checks cover profile migration, the manifest viewport,
Arcade Fit/Stretch configuration, fit-shader generation and effect chaining,
shader syntax, Parent Mode navigation, and theme previews. The generated GLSL
vertex and fragment stages pass `glslangValidator`. The installed handheld
RetroArch version is 1.20.0; the source for that release exposes and updates
`OriginalAspect` from the loaded core geometry.
See the [RetroArch 1.20 video aspect implementation](https://github.com/libretro/RetroArch/blob/v1.20.0/gfx/video_driver.c#L1946-L1966)
and [GLSL uniform setup](https://github.com/libretro/RetroArch/blob/v1.20.0/gfx/drivers_shader/shader_glsl.c#L490-L510).

The abandoned staging directory from the previous interrupted deployment was
absent on Blue and no runtime-update stage was active. The actual hardware unit
is `kiddos-hardware.service` (active); `retropixel-server.service` is not a
systemd unit on this image, although its executable is run by the hardware
service. Blue's storage, Home, runtime-integrity, ConnMan, SSH, journal, and
hardware services were active before this deployment.

Predeployment UI SHA-256 was
`e0e6e28b0cdfd91713520a2bb6fd68a555828b612d349c907a52961a4e5fc2ec`, runtime
manifest SHA-256 was
`fa43de68cb0b3d376033aa15fcf4a1cedf13facca430ce5ff960c490f18bdaf8`, and game
profile SHA-256 was
`4554b4d20d84a17331168fb8a57e46536a11958f504bc6a22740895325ed7e3d`.

Persistent deployment generation `20261211-163639-195078` activated
successfully. Its runtime manifest SHA-256 is
`58684f7bb0825cc58b366d37272eae8c07dc54ec9a5fb1bef60eb78ca290539c`; it
authorizes 95 runtime files. Installed UI SHA-256
`ae9a0eefce8cec506f4ddb52de13d888ab4587cf3308b667fd0f9c073eea5be1` matches
the ARM64 build. The prior UI is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261211-163639-195078`, with
the exact pre-update hash above. The previous manifest is retained at
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261211-163639-195078`.
Rollback is:

```sh
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261211-163639-195078
systemctl restart kiddos-runtime-integrity.service
systemctl restart kiddos-home.service
```

Post-update, the display-profile hash is unchanged. Home, runtime-integrity,
hardware, ConnMan, SSH, and journal-storage services are active; `/storage`
and `/storage/roms` are mounted; no game or media player is running. The
effective authorized runtime inventory contains 95 entries and has zero
checksum mismatches. The integrity service reported one recovered file during
its restart; its log records only a count, not a path. The subsequent
read-only comparison against the active authorized inventory found no drift.
The base inventory alone differs at `.kiddos/kiddos-ui`, as expected because
the active authorized update replaces that factory executable. No reboot or
physical SD operation occurred.

## Physical acceptance

The owner physically accepted this implementation on Blue at runtime
generation `20261211-163639-195078` and confirmed that the Arcade presentation
works as intended. This accepts the simplified horizontal bezel, portrait and
landscape Fit behavior, Stretch behavior, and preservation of the saved scaling
preference when the bezel is disabled. No further physical test is pending for
this change. Other platform coverage and release endurance checks remain in
the Christmas acceptance plan.

Automated previews and shader compilation are engineering evidence; the
acceptance above is the owner's physical result.
