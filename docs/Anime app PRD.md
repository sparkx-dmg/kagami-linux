# Product requirements document: Android anime streaming app

Version 1.0 (draft), 21 December 2026

## 1. Overview

An Android app where a user can discover anime, download episodes over BitTorrent and watch them in one place, with cover art, details and watch history.

## 2. Problem

Using torrents for video normally takes several apps: one to find a release, one to download it and one to play it. Files have messy names, no artwork and no memory of where the viewer stopped.

## 3. Goals and non-goals

**Goals**
- Go from search to playback inside one app.
- Choose a good release automatically, with manual choice available.
- Present downloads as an organised library.

**Non-goals for version 1**
- Hosting or distributing video
- User accounts, social features or comments
- iOS, TV or web versions
- Payments or ads

## 4. Content and legal position

The app does not own or license any anime. Downloading or sharing copyrighted material without permission is infringement. Development, testing and demos use freely licensed torrents. A public release would require a licensed or openly licensed content source.

## 5. Target users

| User | Need |
|---|---|
| Casual viewer | Tap an episode and watch, without understanding torrents |
| Enthusiast | Control over resolution, release group and subtitles |
| Offline viewer | Download on Wi-Fi and watch later |

## 6. User stories

1. As a viewer, I want to search by English or Japanese title, so that I can find a show by the name I know.
2. As a viewer, I want one tap to start an episode, so that I do not have to pick a release.
3. As an enthusiast, I want to see all releases, so that I can choose quality and group.
4. As a viewer, I want to resume where I stopped, so that I do not have to remember the time.
5. As an offline viewer, I want to manage downloads, so that I can control storage.

## 7. Functional requirements

P0 is required for version 1. P1 should be in version 1 if possible. P2 is later.

| ID | Requirement | Priority | Accepted when |
|---|---|---|---|
| FR-01 | Search anime | P0 | Results show cover, title and year |
| FR-02 | Anime details | P0 | Cover, synopsis, genres and episode list are shown |
| FR-03 | Trending and seasonal lists | P1 | Home shows both lists |
| FR-04 | Release list per episode | P0 | Shows resolution, size, group and seeders |
| FR-05 | Recommended release | P0 | Picks a matching, seeded release using the quality setting |
| FR-06 | Download control | P0 | User can start, pause, resume and delete |
| FR-07 | Watch while downloading | P0 | Playback starts before the download completes |
| FR-08 | Video player | P0 | Play, pause, seek, subtitle and audio track choice |
| FR-09 | Resume and watched status | P0 | Position survives an app restart |
| FR-10 | Library and continue watching | P0 | Downloaded and recently watched items are listed |
| FR-11 | Offline playback | P0 | Completed episodes play with no network |
| FR-12 | Settings | P1 | Quality, Wi-Fi only, seeding and subtitle options work |
| FR-13 | Auto-play next episode | P2 | Next episode starts after the current one |
| FR-14 | New episode auto-download | P2 | Followed shows download when a release appears |
| FR-15 | Recommendations | P2 | Suggestions are based on watch history |

## 8. User experience

**Navigation:** Home, Search, Library and Downloads in a bottom bar.

**Main flow:** Search → Anime details → Tap episode → Preparing → Playback.

**Manual flow:** Long press episode → Release sheet → Pick release → Download.

**Principles**
- Cover art first, dark theme by default.
- Plain words for technical states, such as "Finding the episode".
- Every screen has loading, empty and error states.
- A warning appears before mobile data use.

## 9. Non-functional requirements

These are proposed targets, to be checked on real devices.

| ID | Area | Target |
|---|---|---|
| NFR-01 | Start-up | Home usable within 2 seconds |
| NFR-02 | Search | Results within 3 seconds on a normal connection |
| NFR-03 | Playback start | Within 30 seconds for a well-seeded release |
| NFR-04 | Reliability | Downloads recover after an app or device restart |
| NFR-05 | Privacy | No accounts or analytics; history stays on the device |
| NFR-06 | Accessibility | Screen reader labels and scalable text |

## 10. Success measures

Measured through manual test runs, since the app collects no analytics.

- At least 9 of 10 test episodes are matched correctly.
- At least 9 of 10 well-seeded test downloads complete.
- A new tester can play an episode without instructions.

## 11. Risks

| Risk | Response |
|---|---|
| Copyright and app store rejection | Use licensed or free content for any release |
| Release index changes or goes offline | Replaceable source adapter |
| Wrong episode matched | Manual release sheet |
| Few seeders | Offer the next release |
| High battery, data and storage use | Wi-Fi only default, storage warnings |

## 12. Open questions

- Which licensed or free content source would a public release use?
- Should seeding after completion ever be on by default?
- Are tablets in scope for version 1?
