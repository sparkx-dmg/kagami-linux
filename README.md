<p align="center">
  <img src="share/kagami.svg" width="96" height="96" alt="Kagami logo" />
</p>

<h1 align="center">Kagami (Linux)</h1>

<p align="center">
  A native Linux desktop app for anime discovery, library tracking, BitTorrent downloading, and embedded streaming.
</p>

<p align="center">
  <img src="screenshots/home-bento-graphite.png" alt="Kagami Desktop Bento Home (Graphite)" width="100%" />
</p>

## Screenshots

| Desktop Bento (Graphite) | Desktop Bento (Porcelain) |
| --- | --- |
| ![Home Bento Graphite](screenshots/home-bento-graphite.png) | ![Home Bento Porcelain](screenshots/home-bento-porcelain.png) |

| Liquid Glass (Graphite, OpenGL) | Liquid Glass (Porcelain, OpenGL) |
| --- | --- |
| ![Liquid Glass Graphite](screenshots/liquid-glass-graphite.png) | ![Liquid Glass Porcelain](screenshots/liquid-glass-porcelain.png) |

| Search & Genres (OpenGL) | Settings & Glass Opacity (OpenGL) |
| --- | --- |
| ![Search Graphite](screenshots/search-graphite.png) | ![Settings Graphite](screenshots/settings-graphite.png) |

---

## 1. Tech

Kagami is a **native** compiled desktop binary — no Electron, no Chromium, no Node.js runtime. The compiled Arch package is **~575 KB** compressed (~1.2 MB installed) because it links dynamically against shared system libraries.

| Layer | Technology | Role |
| --- | --- | --- |
| Language & Build | **C++17**, **CMake ≥ 3.21**, `pkg-config` | Core backend, networking, torrent engine, player integration, and tests (`-Wall -Wextra`) |
| UI & Rendering | **Qt 6 / Qt Quick (QML)**, **OpenGL** | GPU-accelerated interface (`QSGRendererInterface::OpenGL`), `QtQuick.Effects`, `QtQuick.Shapes` (`CurveRenderer`), `QtQuick.Controls` |
| Liquid Glass Optics | Custom **`QSGRenderNode` + GLSL** (`src/shaders/liquidglass.{vert,frag}`) | Single-pass real-time backdrop refraction, SDF squircle/capsule masks, edge-only chromatic dispersion, Fresnel specular hairline, and tap/impulse ripples (zero per-instance FBOs, no `qsb` build dependency) |
| BitTorrent Engine | **`libtorrent-rasterbar`** + Boost headers | Built-in torrent downloading, sequential piece prioritization for streaming, resume persistence (`.fastresume`), and DHT/tracker networking |
| Video Playback | **`libmpv`** (embedded OpenGL FBO via `MpvItem`) | Hardware-accelerated playback (`vaapi-copy,vaapi,no` when no NVIDIA GPU is present), audio/subtitle track selection, seeking, and fullscreen |
| Local Stream Bridge | **`QTcpServer`** (`src/streamserver.{h,cpp}`) | Token-authenticated loopback HTTP server (`127.0.0.1`) with byte-range (`206 Partial Content` / `416`) support feeding mpv from in-progress or completed torrent files |
| Storage & Caching | **SQLite** (`Qt6::Sql`) + atomic disk cache | Local database for library, watch history, downloads, and settings; bounded 80 MiB image cache (`src/imagecache.{h,cpp}`) |
| Desktop Integration | **`Qt6::DBus`**, **Hyprland IPC**, `Qt6::Svg` | Live Omarchy theme & Hyprland rounding watching (`src/theme.{h,cpp}`), metered network detection, desktop entry, and scalable SVG icon |
| Localization & Tests | JSON i18n (`src/i18n/{en,da}.json`) + **`Qt6::Test`** | 252 synced English/Danish strings and 28 automated offscreen tests covering DB, parsers, stream server, backend, theme, i18n, and QML navigation |

---

## 2. Sources

Kagami contains **no hosted backend, no accounts, and no telemetry**. It talks directly to public sources and stores your personal state locally:

- **AniList GraphQL API** (`https://graphql.anilist.co`) — Anime metadata, cover/banner artwork, trending & seasonal feeds, title search (English/Romaji), genre filtering (`Romance`, `Fantasy`, etc.), tag filtering (`Isekai` via `tag_in: ["Isekai"]`, `minimumTagRank: 50`), and `Newly Released` queries (`RELEASING` / `FINISHED` started within the last 120 days, sorted by `START_DATE_DESC`).
- **Nyaa.si RSS Feeds** (`https://nyaa.si/`) — Parallel HTTP/2 release lookups for Sub, Dub, and Dual-Audio torrents, ranked by quality (`1080p`, `720p`, `480p`, `360p`), seeders, and user preference, with a 5-minute in-memory cache and preconnect on anime selection.
- **BitTorrent Swarm & Trackers** — Peer-to-peer episode transfer via `libtorrent-rasterbar` (includes `http://nyaa.tracker.wf:7777/announce` plus DHT). *(Note: BitTorrent exposes your IP address to peers and uploads while downloading, subject to the **Wi-Fi only** and **Seed after completion** settings.)*
- **Local Data & Cache**
  - Database & downloads: `~/.local/share/kagami/`
  - Cached artwork: `~/.cache/kagami/images/`

---

## 3. Installation

### Option A — Arch / Omarchy (Prebuilt Package, Fastest)

Download `kagami-1.0.0-1-x86_64.pkg.tar.zst` from the [Releases](https://github.com/sparkx-dmg/kagami-linux/releases) page and install it with `pacman`:

```bash
sudo pacman -U kagami-1.0.0-1-x86_64.pkg.tar.zst
```

Pacman automatically resolves required runtime packages (`qt6-base`, `qt6-declarative`, `qt6-multimedia`, `qt6-svg`, `libtorrent-rasterbar`, `mpv`, `sqlite`, `hicolor-icon-theme`) and registers Kagami in your app launcher.

To rebuild from the `PKGBUILD` (e.g., for `aarch64` or newer library versions), download `PKGBUILD` and `kagami-1.0.0-source.tar.gz` from the release page into the same folder and run:

```bash
makepkg -si
```

To remove a pacman install:

```bash
sudo pacman -R kagami
```

### Option B — Build from Source (Arch, Debian/Ubuntu, Fedora)

Install dependencies:

- **Arch / Omarchy:**
  ```bash
  sudo pacman -S --needed \
    base-devel cmake pkgconf \
    qt6-base qt6-declarative qt6-multimedia qt6-svg \
    libtorrent-rasterbar mpv boost sqlite hicolor-icon-theme
  ```
- **Debian / Ubuntu:**
  ```bash
  sudo apt-get update && sudo apt-get install -y \
    build-essential cmake pkg-config \
    qt6-base-dev qt6-declarative-dev qt6-multimedia-dev qt6-svg-dev \
    qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-effects \
    qml6-module-qtquick-layouts qml6-module-qtquick-shapes qml6-module-qtquick-window \
    libtorrent-rasterbar-dev libboost-dev libmpv-dev libsqlite3-dev desktop-file-utils
  ```
- **Fedora:**
  ```bash
  sudo dnf install -y \
    gcc-c++ cmake pkgconf-pkg-config \
    qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtmultimedia-devel qt6-qtsvg-devel \
    rb_libtorrent-devel boost-devel mpv-libs-devel sqlite-devel desktop-file-utils
  ```

Clone, build, test, and install:

```bash
git clone https://github.com/sparkx-dmg/kagami-linux.git
cd kagami-linux

# Build (Release)
./bin/build

# Run offscreen test suite (28 tests)
./bin/test -V

# Install for your user (~/.local) — or use --prefix /usr with sudo
cmake --install build --prefix ~/.local
```

---

## 4. Features

- **Floating Bento Home** — Featured Spotlight carousel with subtle Ken-Burns drift, **Continue Watching** / **Quick Pick** widget, **Genres** 2×2 bento (`Romance`, `Isekai`, `Fantasy`, `Newly Released`), **At a Glance** (`Saved` / `Active` counters with spinning Refresh), and horizontal **Trending** & **Seasonal** shelves.
- **Instant Search & Filtering** — Spotlight-style search bar with debounced AniList lookups, recent searches, idle 6-card genre grid, and dismissible active-filter chip.
- **Real Optical Liquid Glass UI** — Flat, crystal-clear Apple-style Liquid Glass shader with live **Glass opacity** slider (`10%–95%`, default `42%`, persisted in SQLite) and toggle to disable glass effects entirely.
- **5 Curated Themes** — `Omarchy` (follows live `~/.local/state/omarchy/current/theme/colors.toml` & Hyprland rounding), `Graphite`, `Silver`, `Porcelain`, and `Linen`.
- **Fluid Motion & Navigation** — Symmetric floating bottom dock (compact) and top command bar (desktop) with liquid-jelly pill physics, GPU-native origin-anchored morph transitions (Search capsule stretches straight out of the trigger button and collapses cleanly back; Anime cards zoom-morph into Details), and cached ambient artwork backdrops tuned for smooth 60fps performance.
- **Release Picker & Downloads** — Episode list with paginated navigation, grouped Sub / Dub / Dual-Audio release sheet, manual release search override, magnet copy/open, Wi-Fi-only metered guard, and configurable post-completion seeding.
- **Embedded Player & MiniPlayer** — In-window OpenGL `libmpv` playback with seek, mute, volume, subtitle/audio track pickers, fullscreen toggle, and floating MiniPlayer when browsing other pages.
- **Diagnostics & Storage Controls** — Live OS resident memory (RSS) readout, image cache size display, and one-click image cache clear in Settings.
- **Full Keyboard Navigation**

| Key | Action |
| --- | --- |
| `1` – `5` | Home / Search / Library / Downloads / Settings |
| `/` | Open Search (morphs from trigger) |
| `↑` `↓` | Move through results |
| `Return` | Open or select item |
| `Backspace` / `Alt+Left` / `Alt+Right` | Back / Forward |
| `Escape` | Drop focus, exit fullscreen, or go back |
| `Space` | Pause / resume playback |
| `←` `→` | Seek −10s / +10s |
| `F` / `M` | Toggle fullscreen / mute |
| `?` / `Q` | Shortcuts overlay / Quit |

---

## 5. Working

```text
┌────────────────────────────────────────────────────────────────────────┐
│                          Qt Quick / QML UI                             │
│  Main.qml · NavRail · Home · Search · Details · Library · Downloads    │
│  Settings · ReleaseSheet · MiniPlayer · PlayerPage · GlassSurface      │
│  (LiquidGlassItem QSGRenderNode + GLSL shader on OpenGL)               │
└───────────────────────────────┬────────────────────────────────────────┘
                                │ Q_PROPERTY / Q_INVOKABLE / Signals
┌───────────────────────────────▼────────────────────────────────────────┐
│                         Backend (C++17 / Qt 6)                         │
│  metadata.cpp      → AniList GraphQL (discovery, search, tag/genre)    │
│  sourceadapter.cpp → Nyaa.si RSS (parallel HTTP/2, hedged, cached)     │
│  imagecache.cpp    → Bounded 80 MiB atomic disk cache for covers       │
│  database.cpp      → SQLite (library, history, downloads, settings)    │
│  theme.cpp         → Live Omarchy colors.toml & Hyprland rounding      │
│  translator.cpp    → Live JSON i18n loader (en / da)                   │
└───────────┬───────────────────────────────────────────┬────────────────┘
            │                                           │
┌───────────▼──────────────┐             ┌──────────────▼────────────────┐
│  TorrentEngine           │             │  PlayerEngine + MpvItem       │
│  libtorrent-rasterbar    │             │  Embedded libmpv OpenGL FBO   │
│  sequential piece order  │             │  vaapi-copy/vaapi/sw fallback │
└───────────┬──────────────┘             └──────────────▲────────────────┘
            │ piece data / local file                   │ HTTP Byte-Range
            └────────────► StreamServer ────────────────┘
                      127.0.0.1:<port>/<token>/
```

1. **Startup & Theming:** `main.cpp` forces `QSGRendererInterface::OpenGL` (required for embedded `libmpv` and `LiquidGlassItem`), prefers variable `Adwaita Sans` if installed, loads `Translator`, `Theme`, and `Backend`, and mounts `qrc:/Main.qml`.
2. **Discovery & Artwork:** `MetadataService` fetches AniList GraphQL feeds on demand. Artwork URLs pass through `ImageCache` (bounded to 80 MiB with atomic writes and early aborts on oversized/non-image responses), then into `RoundedImage` / `HeroSpotlight` and the low-res `256×160` cached ambient wash behind `GlassSurface`.
3. **Liquid Glass & Transitions:** On OpenGL, every `GlassSurface` renders inside Qt Quick's render pass using one shared compiled GLSL shader (`liquidglass.vert/frag`) sampling the shared half-resolution backdrop texture. On software/offscreen backends (such as CI tests), it automatically falls back to lightweight QML rectangles with zero warnings. Page navigation pauses background FBO motion and animates only the outgoing/incoming items plus a single floating morph capsule for Search.
4. **Finding Releases:** Opening an anime calls `SourceAdapter::preconnect()` to warm TLS while episodes load. Selecting an episode fans out parallel HTTP/2 queries to Nyaa.si (with a 650 ms hedge timer and 5-minute cache), parses Sub/Dub/Dual-Audio releases, and ranks them by preferred quality and seeders.
5. **Downloading & Streaming:** Choosing **Download** or **Stream** hands the magnet/info-hash to `TorrentEngine`. For streaming, `StreamServer` binds strictly to `127.0.0.1` with a random per-session token and serves byte ranges (`206` / `416`) to `PlayerEngine`, which renders directly inside `MpvItem`'s OpenGL FBO while saving playback progress back to SQLite for **Continue Watching**.
6. **Clean Shutdown:** In-flight network replies abort cleanly, `TorrentEngine`'s `AlertBridge` uses mutex + `QPointer` teardown protection, SQLite checkpoints WAL logs, and `libmpv` releases GL resources before exit.

---

## License

MIT — see [LICENSE](LICENSE).
