# Kagami (Linux)

A native Linux desktop app for anime discovery, library tracking, BitTorrent downloading, and embedded streaming — built with **C++17**, **Qt 6 / Qt Quick (QML)**, **libtorrent-rasterbar**, **libmpv**, and **SQLite**.

## Features

- **Discovery & Bento Home** — Featured spotlight, Continue Watching, Quick Pick, Trending & Seasonal shelves, and Genres bento (`Romance`, `Isekai`, `Fantasy`, `Newly Released`).
- **Fast Search & Filtering** — AniList GraphQL search across English/Romaji titles, genre/tag filters, and recent searches.
- **Liquid Glass UI** — Real-time OpenGL SDF refraction glass shader (`src/shaders/liquidglass.{vert,frag}`), live **Glass opacity** slider (`10%–95%`), 5 curated themes (`Omarchy`, `Graphite`, `Silver`, `Porcelain`, `Linen`), symmetric floating dock with spring physics, and origin-anchored morph transitions.
- **Built-in BitTorrent & Streaming** — Integrated `libtorrent-rasterbar` download manager with a local range-capable HTTP stream server and embedded OpenGL `libmpv` video player.
- **Privacy & Local Storage** — No accounts or analytics; watch history, library, and settings live locally in SQLite under `~/.local/share/kagami/`.

## Dependencies (Arch / Omarchy)

```bash
sudo pacman -S --needed \
  base-devel cmake pkgconf \
  qt6-base qt6-declarative qt6-multimedia qt6-svg \
  libtorrent-rasterbar mpv boost sqlite hicolor-icon-theme
```

## Build, Test & Install

```bash
# Build (Release)
./bin/build

# Run automated offscreen test suite
./bin/test -V

# Install to ~/.local
cmake --install build --prefix ~/.local
```

Or download the prebuilt `.pkg.tar.zst` from the [Releases](https://github.com/sparkx-dmg/kagami-linux/releases) page:

```bash
sudo pacman -U kagami-1.0.0-1-x86_64.pkg.tar.zst
```

## License

MIT — see [LICENSE](LICENSE).
