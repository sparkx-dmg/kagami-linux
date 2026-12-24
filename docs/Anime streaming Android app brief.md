# Android anime streaming app: build brief for an LLM

## 1. Your role and the goal

You are helping design an Android app that lets a user search anime, pick an episode, download it over BitTorrent and watch it inside the app, with titles, cover art, synopsis and watch history.

This brief covers architecture, working, features, UI/UX, tech stack and plan.

**Constraints**
- Android only, phones first.
- No project-owned server. Everything runs on the device and calls external services directly.
- AniList supplies metadata. Nyaa.si is a release index behind a replaceable adapter. Video comes from BitTorrent peers.
- Downloading or sharing copyrighted anime without permission is infringement. Develop and test with freely licensed torrents such as Blender's open movies.

## 2. Features

**Core (version 1)**
- Search anime
- Trending and seasonal lists
- Anime details: cover, banner, synopsis, genres, score, episodes
- Release picker showing resolution, size, group and seeders, with a recommended choice
- Download with progress, pause, resume and delete
- Watch while downloading
- Player with subtitles, audio track choice, seek and resume
- Library, watch history and "Continue watching"
- Offline playback of completed downloads

**Later**
- Auto-download new episodes of followed anime
- Auto-play next episode
- Picture-in-picture
- Skip intro
- AniList account sync
- Recommendations based on watch history

## 3. UI and UX

**Style:** dark theme by default, cover art first, Material 3, one accent colour.

**Bottom navigation:** Home, Search, Library, Downloads. Settings opens from Home.

| Screen | Contents | Main action |
|---|---|---|
| Home | Continue watching, trending, this season | Open an anime |
| Search | Search bar, recent searches, cover grid | Open a result |
| Anime details | Banner, cover, title, synopsis, genres, episode list | Play or download an episode |
| Release sheet | Bottom sheet of releases, best one highlighted | Pick a release |
| Downloads | Progress, speed, peers, state | Pause, resume, remove |
| Library | Saved anime, completed episodes, history | Resume watching |
| Player | Full-screen landscape video, controls | Watch |
| Settings | Preferred quality, Wi-Fi only, storage, seeding, subtitles | Change behaviour |

**UX rules**
- One tap on an episode plays it if downloaded. Otherwise it downloads the recommended release and starts playback when buffered.
- Long press on an episode opens the release sheet.
- Every screen has loading, empty and error states with a retry button.
- Show buffering progress in plain words, for example "Preparing episode, 12%".
- Warn before using mobile data or when storage is low.
- Player gestures: double tap to seek 10 seconds, swipe for volume and brightness.

## 4. Tech stack

| Need | Choice |
|---|---|
| Language | Kotlin |
| UI | Jetpack Compose with Material 3 |
| Pattern | MVVM with a repository layer |
| Async | Coroutines and Flow |
| Dependency injection | Hilt |
| Navigation | Navigation Compose |
| AniList API | Apollo Kotlin (GraphQL) |
| RSS requests | OkHttp with an XML parser |
| Images | Coil |
| Database | Room |
| Settings | DataStore |
| Torrents | libtorrent4j |
| Local streaming | NanoHTTPD on 127.0.0.1 |
| Player | Media3 ExoPlayer first, libmpv later for full styled (ASS) subtitles |
| Background work | User-initiated data transfer jobs on Android 14+, foreground service on older versions, WorkManager for periodic checks |

## 5. Architecture

```
[ Compose UI ]
      ^  state            events  v
[ ViewModels ]
      |
[ Repositories ] ---------------- [ Room + DataStore ]
      |
      +---------------+-------------------+
      |               |                   |
[ Metadata ]   [ Source adapter ]   [ Download manager ]
      |               |                   |
 ( AniList )     ( Nyaa.si RSS )    [ Torrent engine ] <--> ( Peers )
                                          |
                                       [ Disk ]
                                          |
                                   [ Stream server ]
                                          |
                                       [ Player ]
```

`[ ]` is inside the app. `( )` is external.

**Layers**
- **UI:** draws state and sends user events. No network or database calls.
- **ViewModel:** holds screen state as a `StateFlow`.
- **Repository:** single point of access for data, decides between cache and network.
- **Data sources:** AniList client, source adapters, database, torrent engine.

**Key interfaces**
- `SourceAdapter.search(titles, episode): List<Release>`
- `TorrentEngine.add(magnet, fileSelector): Flow<DownloadState>`
- `PlayerEngine.play(url, startPosition)`

The interfaces let you replace the release source or the player without rewriting screens.

## 6. How it works

1. **Search:** the app queries AniList and caches titles, synonyms, synopsis and cover.
2. **Select:** the user taps an episode.
3. **Find:** the adapter searches the RSS feed using the titles and episode number.
4. **Parse:** a filename parser extracts group, title, season, episode and resolution.
5. **Rank:** wrong matches and unseeded releases are removed, then the rest are ranked by preferred quality and seeders.
6. **Download:** the torrent engine joins the swarm using the magnet link. For batch torrents it selects only the needed file.
7. **Buffer:** it requests the first pieces (and the last ones if needed) before the rest.
8. **Stream:** the local server answers the player's byte-range requests. Missing ranges get higher priority.
9. **Track:** the position is saved every few seconds. Past 90%, the episode is marked watched.

**Download states:** queued, fetching metadata, downloading, paused, completed, stalled, failed.

## 7. Data model

| Entity | Fields |
|---|---|
| Anime | anilistId, titles, synonyms, coverUrl, synopsis, genres |
| Episode | id, animeId, number, title |
| Download | id, episodeId, infoHash, filePath, state, progress |
| WatchProgress | episodeId, positionMs, watched, updatedAt |

## 8. Platform and safety requirements

- Store videos in app-specific storage, which needs no storage permission.
- Ask for notification permission and show download progress.
- Do not rely on a `dataSync` foreground service for long downloads: Android 15+ limits it to 6 hours in 24.
- Bind the stream server to 127.0.0.1 and require a random token in its URL.
- Treat torrent file names as untrusted and block paths that leave the download folder.
- Default to Wi-Fi only and stop seeding when a download completes. Tell the user that BitTorrent also uploads during a download.

## 9. Build plan

| Phase | Build | Done when |
|---|---|---|
| 1 | Project setup, navigation, theme | All screens open with placeholder data |
| 2 | AniList search and details, Room cache | Real anime show and reopen offline |
| 3 | Player with a local video file, watch progress | Video resumes where it stopped |
| 4 | Torrent engine with a legal test magnet | Download survives leaving the app |
| 5 | Stream while downloading | Playback and seeking work on a partial file |
| 6 | Source adapter, parser, ranking | The correct episode is chosen from sample feeds |
| 7 | Library, downloads screen, settings, error states | Every failure shows a clear message |
| 8 | Testing and polish | Unit tests for parser and ranking, tests on real devices |

## 10. How to respond to this brief

Work one phase at a time. For each phase, explain the design first, list the files involved, state the risks, and wait for confirmation before moving on.
