# Anime streaming app: end-to-end architecture

## 1. System definition

A desktop app that searches for anime, downloads episodes over BitTorrent and plays them.

- **Input:** a search query and an episode choice from the user.
- **Output:** video playback with title, cover, synopsis and saved watch progress.
- **Metadata source:** AniList.
- **Release index:** Nyaa.si.
- **Video source:** other BitTorrent peers. Nyaa.si does not send the video.
- **Constraint:** downloading or sharing copyrighted anime without permission is infringement. Use licensed or free content.

## 2. Architecture diagram

```
                          [ User interface ]
                                  ^
                                  | requests and responses
                                  v
                          [ Backend API ] <-------> [ Database ]
                                  |
          +-----------------------+-----------------------+
          |                       |                       |
          v                       v                       v
 [ Metadata service ]     [ Source adapter ]      [ Torrent engine ]
          ^                       ^                       ^
          |                       |                       |
          v                       v                       v
     ( AniList )             ( Nyaa.si )              ( Peers )

 Playback path:

 [ Torrent engine ] -> [ Disk ] -> [ Stream server ] -> [ Video player ]
                                                             |
                               watch position                v
                      [ Database ] <------------------ [ Backend API ]
```

`[ ]` is part of the app. `( )` is an external system.

## 3. Components

| Component | Receives | Does | Returns | Example tool |
|---|---|---|---|---|
| User interface | Clicks and typing | Shows results, anime pages, progress | Requests to backend | HTML, CSS, JS in pywebview |
| Backend API | Interface requests | Coordinates all other components | Data and status | FastAPI |
| Metadata service | Query or AniList ID | Fetches and caches anime details | Titles, cover, synopsis, episode count | AniList GraphQL |
| Source adapter | Anime titles and episode number | Searches, parses, filters and ranks releases | Best release and its magnet link | Python, anitopy |
| Torrent engine | Magnet link | Finds peers and downloads pieces | Files and progress | libtorrent |
| Database | Records | Stores library and history | Records | SQLite |
| Stream server | Byte-range request | Serves downloaded parts of the file | Video bytes | Local HTTP server |
| Video player | Local video URL | Decodes video and renders subtitles | Playback position | mpv |

## 4. How it works

### 4.1 Search

1. The interface sends the query to the backend.
2. The metadata service sends a GraphQL request to `https://graphql.anilist.co`.
3. AniList returns the ID, titles (romaji, English, native), synonyms, cover URL, synopsis and episode count.
4. The backend caches this in the database and the cover image on disk.
5. The interface shows the results.

### 4.2 Finding a release

1. The user picks an episode.
2. The source adapter reads the Nyaa.si RSS search feed:

```
https://nyaa.si/?page=rss&q=Frieren+05&c=1_2
```

`q` is the search text. `c=1_2` is the English-translated anime category.

3. Each result includes a title, size, seeder count and info hash.
4. The adapter parses each release name into group, title, episode and resolution.
5. It removes wrong titles, wrong episodes and releases with no seeders.
6. It ranks the rest by preferred resolution, then seeder count.
7. It builds a magnet link: `magnet:?xt=urn:btih:<info_hash>`, optionally with tracker addresses.

### 4.3 Downloading

1. The torrent engine receives the magnet link.
2. It finds peers through trackers or the DHT (a peer-to-peer lookup network).
3. It gets the file list and piece hashes from those peers.
4. For a batch torrent, it selects only the file for the chosen episode.
5. It downloads pieces from many peers and checks each against its hash.
6. It writes the pieces to disk and reports progress to the backend.

### 4.4 Playback

1. The engine prioritizes the first pieces, plus the last ones if the player needs the file's index.
2. When enough has arrived, the backend gives the player a local URL.
3. The player requests byte ranges from the stream server.
4. If a range is not downloaded yet, the server waits and the engine raises the priority of those pieces.
5. The player renders video and subtitles.

### 4.5 Saving progress

1. The backend reads the position from mpv through its JSON IPC interface.
2. It saves the position every few seconds.
3. Past about 90%, it marks the episode as watched.
4. Next time, playback resumes from the saved position.

## 5. Download states

```
queued -> fetching_metadata -> downloading -> completed
                 |                  |
                 v                  v
              failed             stalled -> try another release
```

## 6. Backend endpoints

| Endpoint | Purpose |
|---|---|
| `GET /search?q=` | Search anime |
| `GET /anime/{id}` | Anime details and episodes |
| `POST /episodes/{id}/download` | Find a release and start downloading |
| `GET /downloads/{id}` | State and progress |
| `POST /episodes/{id}/play` | Start the player |
| `GET /stream/{file_id}` | Video byte ranges |

## 7. Data model

| Table | Fields |
|---|---|
| anime | anilist_id (key), title, cover_path, synopsis |
| episode | id (key), anime_id, number, title |
| file | id (key), episode_id, info_hash, path, download_status |
| progress | episode_id (key), position_seconds, watched, last_watched |

One anime has many episodes. One episode can have several files and one progress record.

## 8. Failure handling

| Failure | Response |
|---|---|
| AniList unreachable | Show cached details |
| Nyaa.si unreachable | Keep the local library usable and retry later |
| No matching release | Try alternate titles, then tell the user |
| No seeders or stalled | Try the next ranked release |
| Download slower than playback | Pause and buffer |
| Disk full | Stop the download and tell the user |

## 9. Design principles

- **Separation of metadata and source:** anime details do not depend on the release index.
- **Replaceable source adapter:** only this component knows about Nyaa.si.
- **Background downloading:** the interface stays responsive.
- **Local-first:** downloaded episodes and history work offline.
