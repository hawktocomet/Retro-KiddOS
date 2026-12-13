# Christmas handheld manual content fallback — 2026-12-09

Use this with the previously working `KiddOS-release-christmas-2026` software
on a separate copy or candidate card. Keep the original working release card,
the failing card, source firmware images, and original entertainment files
unchanged. Copy selected entertainment files to the card; do not move or rename
the source files.

The KiddOS GAMES partition is the device's `/storage/roms` root. Place the
folders below at the root of that partition. KiddOS discovers content and
artwork from the directory layout. Parent Center on the handheld owns featured
items, visibility, Direct Play versus Choose & Play, and collection ordering.
Do not copy configuration files from another handheld or edit `slots.conf` or
`experience.conf` to manage content.

## Games

Copy each game into its platform folder with a same-stem image beside it. PNG
artwork is the simplest choice. Supported groups are `gb`, `gbc`, `gba`, `nes`,
`snes`, `genesis` (or `megadrive`), `ngp`, `ngpc`, and `arcade`.

```text
GAMES/
  gb/
    Tetris.gb
    Tetris.png
  nes/
    Example Game.nes
    Example Game.png
```

The folder identifies ambiguous `.zip` and `.bin` files. Arcade sets must match
the FBNeo core and required dependencies installed on the handheld. Keep R-Type
pending review until its exact set compatibility is confirmed; a title or
artwork match alone does not validate an arcade ROM set.

## Movies

Movie discovery is nonrecursive in `movies/`. Supported files are `.mp4`,
`.mkv`, `.avi`, `.mov`, and `.m4v`. Add a same-stem `.png` or `.jpg` poster.

```text
GAMES/
  movies/
    Example Movie.mp4
    Example Movie.png
```

## Music playlists

Create one directory per playlist below `music/`. Put `cover.png` or
`cover.jpg` in the playlist folder and copy at least one supported audio track
(`.mp3`, `.m4a`, `.aac`, `.flac`, `.ogg`, `.opus`, `.wav`, or `.wma`). Use
zero-padded prefixes to keep the intended order clear.

```text
GAMES/
  music/
    Family Favorites/
      cover.png
      0001 - First Track.mp3
      0002 - Second Track.m4a
```

Optional per-track artwork uses the full audio filename followed by
`.cover.png` or `.cover.jpg`, for example `0001 - First Track.mp3.cover.png`.

## Television

Create one show directory, a show poster, and a zero-padded `Season NN`
directory. Name episodes with the season and episode number so alphabetical
order is playback order.

```text
GAMES/
  tvshows/
    Example Show/
      poster.jpg
      Season 01/
        Example Show - S01E01 - First Episode.mp4
        Example Show - S01E02 - Second Episode.mp4
```

Supported episode files are `.mp4`, `.mkv`, `.avi`, `.mov`, `.m4v`, and
`.webm`. Keep specials in `Season 00`. If a season or episode number is
ambiguous, resolve it before copying rather than guessing.

## Safe manual workflow

1. Use a separate candidate card or a copy of the working release card.
2. Confirm the destination is its `GAMES` partition before copying.
3. Copy only selected entertainment and artwork into the layouts above.
4. Finish all copies and use the computer's safe-removal action before
   disconnecting the card.
5. On the handheld, use Parent Center to select featured content or arrange
   Choose & Play collections. KiddOS will retain its own configuration.
6. Keep the failing card and original working card untouched until the new card
   passes owner testing.

This manual path bypasses Media Manager. It does not make a new factory image,
prove a copied ROM launches, or establish physical acceptance of the recovery
candidate.
