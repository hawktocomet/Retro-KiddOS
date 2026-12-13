# KiddOS minimal gameplay bezel

`kiddos-minimal-bezel.svg` is the editable source; the 720×720 transparent PNG
is the runtime asset used by RetroArch. The corner marks are original KiddOS
artwork and contain no third-party overlay, game logo or character art. The
center remains transparent so the core keeps its aspect-preserving viewport.

Regenerate the PNG with:

```sh
rsvg-convert -w 720 -h 720 -o kiddos-minimal-bezel.png kiddos-minimal-bezel.svg
```
