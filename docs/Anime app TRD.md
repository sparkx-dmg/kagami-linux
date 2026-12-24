# Technical requirements document: Android anime streaming app

Version 1.0 (draft), 21 December 2026. Requirement IDs (FR, NFR) refer to the PRD.

## 1. Scope

A client-only Android app. There is no project-owned server. Proposed minimum version is Android 8.0 (API 26), targeting the latest stable API.

External services:
- AniList GraphQL API for metadata
- Nyaa.si RSS as a release index, behind an adapter
- BitTorrent peers for file data

## 2. Architecture

MVVM with a repository layer and one-way data flow.

```
[ Compose screens ] -> events -> [ ViewModels ] -> [ Repositories ]
[ Compose screens ] <- state  <- [ ViewModels ] <- [ Repositories ]

[ Repositories ] -> [ AniList client ]     -> ( AniList )
                 -> [ Source adapter ]     -> ( Nyaa.si )
                 -> [ Room, DataStore ]
                 -> [ Download manager ]   -> [ Torrent engine ] <-> ( Peers )

[ Torrent engine ] -> [ Disk ] -> [ Stream server ] -> [ Player engine ]
```

## 3. Technology

| Need | Choice |
|---|---|
| Language | Kotlin |
| UI | Jetpack Compose, Material 3, Navigation Compose |
| Async | Coroutines, Flow |
| Dependency injection | Hilt |
| GraphQL | Apollo Kotlin |
| HTTP | OkHttp |
| Images | Coil |
| Storage | Room, DataStore |
| Torrent | libtorrent4j |
| Local server | NanoHTTPD |
| Player | Media3 ExoPlayer; libmpv later for full ASS styling |

## 4. Modules

| Module | Responsibility | Covers |
|---|---|---|
| `app` | Start-up, navigation, dependency setup | All |
| `core:data` | Repositories, Room, settings | FR-09, FR-10, FR-12 |
| `core:metadata` | AniList client and cache | FR-01, FR-02, FR-03 |
| `core:source` | Adapters, parser, ranking | FR-04, FR-05 |
| `core:torrent` | Engine wrapper, download jobs | FR-06, FR-11 |
| `core:stream` | Local HTTP server | FR-07 |
| `feature:*` | Screens and ViewModels | FR-01 to FR-12 |
| `feature:player` | Player and progress tracking | FR-08, FR-09 |

## 5. Core interfaces

```kotlin
interface SourceAdapter {
    suspend fun search(titles: List<String>, episode: Int): List<Release>
}

interface TorrentEngine {
    fun add(magnet: String, episode: Int): Flow<DownloadStatus>
    fun pause(infoHash: String)
    fun resume(infoHash: String)
    fun remove(infoHash: String, deleteFiles: Boolean)
    fun prioritise(infoHash: String, byteRange: LongRange)
}

interface PlayerEngine {
    fun play(url: String, startPositionMs: Long)
    val positionMs: StateFlow<Long>
}
```

## 6. External integrations

### 6.1 AniList

`POST https://graphql.anilist.co`

```graphql
query ($search: String, $page: Int) {
  Page(page: $page, perPage: 20) {
    media(search: $search, type: ANIME) {
      id
      title { romaji english native }
      synonyms
      coverImage { extraLarge }
      bannerImage
      description
      genres
      episodes
      seasonYear
    }
  }
}
```

Cache responses, delay search while the user types and obey the rate limit headers.

### 6.2 Nyaa.si RSS

`GET https://nyaa.si/?page=rss&q={query}&c=1_2`

Fields used: `title`, `pubDate`, `nyaa:seeders`, `nyaa:size`, `nyaa:infoHash`, `nyaa:trusted`.

Magnet link: `magnet:?xt=urn:btih:{infoHash}` plus tracker addresses.

## 7. Matching and ranking

1. Query with the romaji title, then the English title, then synonyms.
2. Parse group, title, season, episode, resolution and version from each name.
3. Normalise titles (case, punctuation, season wording).
4. Reject wrong title, season or episode, and zero seeders.
5. Rank by preferred resolution, trusted flag, then seeders.
6. If confidence is low, show the release sheet instead of auto-picking.

Absolute numbering (episode 31 meaning season 2, episode 3) needs an offset calculated from earlier seasons.

## 8. Downloading

- State machine: `QUEUED → METADATA → DOWNLOADING → COMPLETED`, with `PAUSED`, `STALLED` and `FAILED`.
- For batches, give the chosen file priority and skip the others.
- Save torrent resume data periodically and on pause (NFR-04).
- Mark as stalled after a set time with no data.
- Android 14+: user-initiated data transfer job, scheduled while the app is visible, with a notification.
- Android 8 to 13: foreground service.
- Avoid a `dataSync` foreground service on newer versions, since Android 15+ limits it to 6 hours in 24.
- Stop seeding on completion by default.

## 9. Streaming and playback

- Server listens only on `127.0.0.1`, with a random port and a per-session token.
- URL: `http://127.0.0.1:{port}/{token}/{fileId}`
- Support `Range` requests and reply `206 Partial Content`.
- Prioritise the first and last pieces, then pieces ahead of the playback position.
- Block on missing pieces and raise their deadline.
- Allow cleartext traffic for `127.0.0.1` only, in the network security configuration.
- Save position every 5 seconds and on exit; mark watched at 90%.

## 10. Data model

| Table | Columns | Keys |
|---|---|---|
| anime | anilistId, titleRomaji, titleEnglish, synonyms, coverUrl, synopsis, genres, updatedAt | PK anilistId |
| episode | id, animeId, number, title | PK id; unique (animeId, number) |
| download | id, episodeId, infoHash, fileIndex, path, state, bytesDone, bytesTotal | PK id; index infoHash |
| watch_progress | episodeId, positionMs, durationMs, watched, updatedAt | PK episodeId |

Settings in DataStore: preferred resolution, Wi-Fi only, seeding, subtitle language.

## 11. Permissions and security

- `INTERNET`, `ACCESS_NETWORK_STATE`, `POST_NOTIFICATIONS`
- `RUN_USER_INITIATED_JOBS`, `FOREGROUND_SERVICE`
- Videos go in app-specific storage, so no storage permission is needed.
- Sanitise torrent file paths and reject any that leave the download folder.
- Treat RSS and metadata text as untrusted.
- Tell users that peers can see their IP address and that BitTorrent uploads while downloading.

## 12. Error handling

| Condition | Behaviour |
|---|---|
| No network | Show library and cached data |
| AniList error or rate limit | Use cache, retry with backoff |
| Source unavailable | Message with retry |
| No match | Offer manual search |
| Stalled download | Offer the next release |
| Low storage | Check before starting; pause if it runs out |
| Unsupported video | Show the reason and offer another release |

## 13. Testing

| Type | What |
|---|---|
| Unit | Parser, ranking, state machine, Range handling |
| Integration | AniList client with mock responses, Room migrations |
| Device | Freely licensed torrents, restarts, network switching |
| UI | Search to playback flow |

A test source adapter returns magnet links for freely licensed videos, so the whole flow can be tested without copyrighted content.

## 14. Delivery order

1. App shell and theme
2. Metadata and cache
3. Player with local files
4. Torrent engine and background jobs
5. Stream server
6. Source adapter and matching
7. Library, settings and error states
8. Testing and polish
