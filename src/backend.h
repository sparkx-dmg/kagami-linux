#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class Database;
class ImageCache;
class MetadataService;
class PlayerEngine;
class SourceAdapter;
class StreamServer;
class TorrentEngine;

// Backend — coordinates AniList metadata, Nyaa.si release discovery, SQLite
// library/history/settings, torrent capability status, local HTTP streaming,
// and mpv playback. Exposed to QML as `backend`.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString activeFilter READ activeFilter NOTIFY activeFilterChanged)
    Q_PROPERTY(QVariantList trending READ trending NOTIFY trendingChanged)
    Q_PROPERTY(QVariantList seasonal READ seasonal NOTIFY seasonalChanged)
    Q_PROPERTY(bool homeLoading READ homeLoading NOTIFY homeLoadingChanged)
    Q_PROPERTY(QString homeError READ homeError NOTIFY homeErrorChanged)

    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)
    Q_PROPERTY(QStringList recentSearches READ recentSearches NOTIFY recentSearchesChanged)
    Q_PROPERTY(QVariantList library READ library NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList downloads READ downloads NOTIFY downloadsChanged)
    Q_PROPERTY(QVariantList continueWatching READ continueWatching NOTIFY continueWatchingChanged)
    Q_PROPERTY(QVariantList watchHistory READ watchHistory NOTIFY watchHistoryChanged)

    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool detailsLoading READ detailsLoading NOTIFY detailsLoadingChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

    Q_PROPERTY(QVariantMap currentAnime READ currentAnime NOTIFY currentAnimeChanged)
    Q_PROPERTY(QVariantList currentEpisodes READ currentEpisodes NOTIFY currentEpisodesChanged)
    Q_PROPERTY(bool currentAnimeInLibrary READ currentAnimeInLibrary NOTIFY currentAnimeInLibraryChanged)
    Q_PROPERTY(QVariantMap selectedEpisode READ selectedEpisode NOTIFY selectedEpisodeChanged)

    Q_PROPERTY(bool releaseSheetOpen READ releaseSheetOpen NOTIFY releaseSheetOpenChanged)
    Q_PROPERTY(QVariantList releases READ releases NOTIFY releasesChanged)
    Q_PROPERTY(QVariantList subQualities READ subQualities NOTIFY releasesChanged)
    Q_PROPERTY(QVariantList dubQualities READ dubQualities NOTIFY releasesChanged)
    Q_PROPERTY(bool releasesLoading READ releasesLoading NOTIFY releasesLoadingChanged)
    Q_PROPERTY(QString releasesError READ releasesError NOTIFY releasesErrorChanged)

    Q_PROPERTY(bool playerPlaying READ playerPlaying NOTIFY playerPlayingChanged)
    Q_PROPERTY(bool playerPaused READ playerPaused NOTIFY playerPausedChanged)
    Q_PROPERTY(qint64 playerPositionMs READ playerPositionMs NOTIFY playerPositionMsChanged)
    Q_PROPERTY(qint64 playerDurationMs READ playerDurationMs NOTIFY playerDurationMsChanged)
    Q_PROPERTY(QString playerTitle READ playerTitle NOTIFY playerTitleChanged)
    Q_PROPERTY(QString playerSubtitle READ playerSubtitle NOTIFY playerTitleChanged)
    Q_PROPERTY(QString playerCoverUrl READ playerCoverUrl NOTIFY playerTitleChanged)
    Q_PROPERTY(bool playerBuffering READ playerBuffering NOTIFY playerBufferingChanged)
    Q_PROPERTY(int playerVolume READ playerVolume WRITE setPlayerVolume NOTIFY playerVolumeChanged)
    Q_PROPERTY(bool playerMuted READ playerMuted WRITE setPlayerMuted NOTIFY playerMutedChanged)
    Q_PROPERTY(QVariantList playerAudioTracks READ playerAudioTracks NOTIFY playerTracksChanged)
    Q_PROPERTY(QVariantList playerSubtitleTracks READ playerSubtitleTracks NOTIFY playerTracksChanged)

    Q_PROPERTY(bool preparing READ preparing NOTIFY preparingChanged)
    Q_PROPERTY(QString preparingTitle READ preparingTitle NOTIFY preparingChanged)
    Q_PROPERTY(QString preparingText READ preparingText NOTIFY preparingChanged)
    Q_PROPERTY(qreal preparingProgress READ preparingProgress NOTIFY preparingChanged)

    Q_PROPERTY(int totalEpisodes READ totalEpisodes NOTIFY currentEpisodesChanged)
    Q_PROPERTY(QString episodeRange READ episodeRange NOTIFY currentEpisodesChanged)

    Q_PROPERTY(bool meteredConnection READ meteredConnection NOTIFY meteredConnectionChanged)
    Q_PROPERTY(bool meteredBlocked READ meteredBlocked NOTIFY meteredConnectionChanged)

    Q_PROPERTY(bool torrentAvailable READ torrentAvailable CONSTANT)
    Q_PROPERTY(QString torrentUnavailableReason READ torrentUnavailableReason CONSTANT)

    Q_PROPERTY(QString preferredQuality READ preferredQuality WRITE setPreferredQuality NOTIFY settingsChanged)
    Q_PROPERTY(bool wifiOnly READ wifiOnly WRITE setWifiOnly NOTIFY settingsChanged)
    Q_PROPERTY(bool seedAfterComplete READ seedAfterComplete WRITE setSeedAfterComplete NOTIFY settingsChanged)
    Q_PROPERTY(QString subtitleLanguage READ subtitleLanguage WRITE setSubtitleLanguage NOTIFY settingsChanged)
    Q_PROPERTY(QString titleLanguage READ titleLanguage WRITE setTitleLanguage NOTIFY settingsChanged)
    Q_PROPERTY(QString uiTheme READ uiTheme NOTIFY uiThemeChanged)
    Q_PROPERTY(bool glassEffects READ glassEffects NOTIFY glassEffectsChanged)
    Q_PROPERTY(double glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY glassOpacityChanged)
    Q_PROPERTY(qint64 imageCacheBytes READ imageCacheBytes NOTIFY imageCacheBytesChanged)
    Q_PROPERTY(double memoryUsageMb READ memoryUsageMb NOTIFY memoryUsageMbChanged)

public:
    explicit Backend(const QString &dbPath = {}, bool autoFetchHome = true, QObject *parent = nullptr);
    ~Backend() override;

    QString query() const { return m_query; }
    QString activeFilter() const { return m_activeFilter; }
    QVariantList trending() const { return m_trending; }
    QVariantList seasonal() const { return m_seasonal; }
    bool homeLoading() const { return m_homeLoading; }
    QString homeError() const { return m_homeError; }

    QVariantList searchResults() const { return m_searchResults; }
    QStringList recentSearches() const { return m_recentSearches; }
    QVariantList library() const { return m_library; }
    QVariantList downloads() const { return m_downloads; }
    QVariantList continueWatching() const { return m_continueWatching; }
    QVariantList watchHistory() const { return m_watchHistory; }

    bool loading() const { return m_loading; }
    bool detailsLoading() const { return m_detailsLoading; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }

    QVariantMap currentAnime() const { return m_currentAnime; }
    QVariantList currentEpisodes() const { return m_currentEpisodes; }
    bool currentAnimeInLibrary() const { return m_currentAnimeInLibrary; }
    QVariantMap selectedEpisode() const { return m_selectedEpisode; }

    bool releaseSheetOpen() const { return m_releaseSheetOpen; }
    QVariantList releases() const { return m_releases; }
    QVariantList subQualities() const { return m_subQualities; }
    QVariantList dubQualities() const { return m_dubQualities; }
    bool releasesLoading() const { return m_releasesLoading; }
    QString releasesError() const { return m_releasesError; }

    bool playerPlaying() const { return m_playerPlaying; }
    bool playerPaused() const { return m_playerPaused; }
    qint64 playerPositionMs() const { return m_playerPositionMs; }
    qint64 playerDurationMs() const { return m_playerDurationMs; }
    QString playerTitle() const { return m_playerTitle; }
    QString playerSubtitle() const { return m_playerSubtitle; }
    QString playerCoverUrl() const { return m_playerCoverUrl; }
    bool playerBuffering() const { return m_playerBuffering; }
    int playerVolume() const;
    bool playerMuted() const;
    QVariantList playerAudioTracks() const;
    QVariantList playerSubtitleTracks() const;

    bool preparing() const { return m_preparing; }
    QString preparingTitle() const { return m_preparingTitle; }
    QString preparingText() const { return m_preparingText; }
    qreal preparingProgress() const { return m_preparingProgress; }

    int totalEpisodes() const { return m_currentEpisodes.size(); }
    QString episodeRange() const { return m_episodeRange; }

    bool meteredConnection() const;
    bool meteredBlocked() const { return isMeteredBlocked(); }

    bool torrentAvailable() const;
    QString torrentUnavailableReason() const;

    QString preferredQuality() const { return m_preferredQuality; }
    bool wifiOnly() const { return m_wifiOnly; }
    bool seedAfterComplete() const { return m_seedAfterComplete; }
    QString subtitleLanguage() const { return m_subtitleLanguage; }
    QString titleLanguage() const { return m_titleLanguage; }
    QString uiTheme() const { return m_uiTheme; }
    bool glassEffects() const { return m_glassEffects; }
    double glassOpacity() const { return m_glassOpacity; }
    qint64 imageCacheBytes() const { return m_imageCacheBytes; }
    double memoryUsageMb() const { return m_memoryUsageMb; }

    Q_INVOKABLE void setQuery(const QString &query);
    Q_INVOKABLE void setSelectedEpisodeIndex(int index);
    Q_INVOKABLE void setPreferredQuality(const QString &quality);
    Q_INVOKABLE void setWifiOnly(bool wifiOnly);
    Q_INVOKABLE void setSeedAfterComplete(bool seed);
    Q_INVOKABLE void setSubtitleLanguage(const QString &lang);
    Q_INVOKABLE void setTitleLanguage(const QString &lang);
    Q_INVOKABLE void setUiTheme(const QString &themeId);
    Q_INVOKABLE void setGlassEffects(bool enabled);
    Q_INVOKABLE void setGlassOpacity(double value);
    Q_INVOKABLE void clearImageCache();
    Q_INVOKABLE void refreshDiagnostics();

    // Home
    Q_INVOKABLE void refreshHome();
    Q_INVOKABLE void resetHomeError();

    // Search
    Q_INVOKABLE void search();
    Q_INVOKABLE void browseGenre(const QString &genre);
    Q_INVOKABLE void clearBrowseFilter();
    Q_INVOKABLE void runSearchQuery(const QString &query);
    Q_INVOKABLE void clearSearchHistory();
    Q_INVOKABLE void selectAnime(int anilistId);

    // Episodes & Releases
    Q_INVOKABLE void openEpisodeReleases(int index);
    Q_INVOKABLE void searchReleasesManual(const QString &query);
    Q_INVOKABLE void retryEpisodeReleases();
    Q_INVOKABLE void closeReleaseSheet();
    Q_INVOKABLE void streamBestRelease(int index = -1);
    Q_INVOKABLE void streamEpisode();
    Q_INVOKABLE void downloadRelease(const QVariantMap &release);
    Q_INVOKABLE void streamRelease(const QVariantMap &release);
    Q_INVOKABLE void streamDownload(const QString &infoHash);
    Q_INVOKABLE void cancelPreparing();
    Q_INVOKABLE void allowMeteredOnce();
    Q_INVOKABLE void copyMagnet(const QString &magnetLink);
    Q_INVOKABLE void openMagnet(const QString &magnetLink);
    Q_INVOKABLE void pauseDownload(const QString &infoHash);
    Q_INVOKABLE void resumeDownload(const QString &infoHash);
    Q_INVOKABLE void cancelDownload(const QString &infoHash);

    // Player
    Q_INVOKABLE void playLocalFile(int episodeId, const QString &filePath, qint64 startPositionMs = -1);
    Q_INVOKABLE void pausePlayer();
    Q_INVOKABLE void resumePlayer();
    Q_INVOKABLE void stopPlayer();
    Q_INVOKABLE void seekPlayer(qint64 positionMs);
    Q_INVOKABLE void seekPlayerRelative(qint64 deltaMs);
    Q_INVOKABLE void setPlayerVolume(int volume);
    Q_INVOKABLE void setPlayerMuted(bool muted);
    Q_INVOKABLE void setPlayerAudioTrack(int id);
    Q_INVOKABLE void setPlayerSubtitleTrack(int id);
    Q_INVOKABLE void setPlayerSubtitleMarginY(int marginPx);
    Q_INVOKABLE void attachMpvItem(QObject *item);

    // Library & History
    Q_INVOKABLE void toggleLibrary(int anilistId);
    Q_INVOKABLE bool isInLibrary(int anilistId) const;
    Q_INVOKABLE void toggleEpisodeWatched(int episodeId);
    Q_INVOKABLE void removeHistoryItem(int episodeId);

    // Utility
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearStatus();
    Q_INVOKABLE QString formatDuration(qint64 ms) const;
    Q_INVOKABLE QString formatBytes(qreal bytes) const;
    Q_INVOKABLE QString formatSpeed(qreal bytesPerSec) const;

    // Exposed for tests to seed realistic state without network access.
    Database *database() const { return m_database; }
    void applyTrendingForTest(const QVariantList &items);
    void applySeasonalForTest(const QVariantList &items);
    void applySearchResultsForTest(const QVariantList &items);
    void applyDetailsForTest(const QVariantMap &details);
    void applyReleasesForTest(const QVariantList &releases, const QString &error = {});

signals:
    void queryChanged();
    void activeFilterChanged();
    void trendingChanged();
    void seasonalChanged();
    void homeLoadingChanged();
    void homeErrorChanged();
    void searchResultsChanged();
    void recentSearchesChanged();
    void libraryChanged();
    void downloadsChanged();
    void continueWatchingChanged();
    void watchHistoryChanged();
    void loadingChanged();
    void detailsLoadingChanged();
    void statusChanged();
    void errorChanged();
    void currentAnimeChanged();
    void currentEpisodesChanged();
    void currentAnimeInLibraryChanged();
    void selectedEpisodeChanged();
    void releaseSheetOpenChanged();
    void releasesChanged();
    void releasesLoadingChanged();
    void releasesErrorChanged();
    void playerPlayingChanged();
    void playerPausedChanged();
    void playerPositionMsChanged();
    void playerDurationMsChanged();
    void playerTitleChanged();
    void playerBufferingChanged();
    void playerVolumeChanged();
    void playerMutedChanged();
    void playerTracksChanged();
    void preparingChanged();
    void meteredConnectionChanged();
    void settingsChanged();
    void uiThemeChanged();
    void glassEffectsChanged();
    void glassOpacityChanged();
    void imageCacheBytesChanged();
    void memoryUsageMbChanged();

private:
    void setLoading(bool loading);
    void setActiveFilter(const QString &filter);
    void setDetailsLoading(bool loading);
    void setHomeLoading(bool loading);
    void setHomeError(const QString &error);
    void setStatus(const QString &status);
    void setError(const QString &error);

    bool isMeteredBlocked() const;
    void syncWifiPauseState();
    QString pickDisplayTitle(const QString &romaji, const QString &english) const;
    QString releaseLabel(const QVariantMap &release) const;
    QVariantMap decorateAnimeMap(const QVariantMap &raw, bool prefetchImages = true) const;
    QVariantMap findCachedAnimeMap(int anilistId) const;
    void cacheAnimeList(const QVariantList &items);
    void cacheAnimeMap(const QVariantMap &m);
    void loadCachedFeeds();
    void loadSettings();
    void refreshLibrary();
    void refreshDownloads();
    void refreshHistory();
    void rebuildCurrentEpisodes(int anilistId, int episodeCount);
    void updateEpisodeDownloadProgress(const QString &infoHash, const QString &state,
                                       qint64 bytesDone, qint64 bytesTotal);
    void saveProgress(int episodeId, qint64 positionMs, qint64 durationMs, bool force = false);
    void relabelAllTitles();
    void updateHomeLoadingState();
    void setPreparingState(bool active, const QString &title = {}, const QString &text = {},
                           qreal progress = 0.0, const QString &infoHash = {});
    void clearPreparingState();
    void beginTorrentForRelease(const QVariantMap &release, bool autoPlay);
    void startStreamingTorrent(const QString &infoHash);
    void checkAutoPlay(const QString &infoHash);
    void rebuildQualityBuckets();

    QString m_query;
    QString m_activeFilter;
    QVariantList m_trending;
    QVariantList m_seasonal;
    bool m_trendingPending = false;
    bool m_seasonalPending = false;
    bool m_homeLoading = false;
    QString m_homeError;

    QVariantList m_searchResults;
    QStringList m_recentSearches;
    QVariantList m_library;
    QVariantList m_downloads;
    QVariantList m_continueWatching;
    QVariantList m_watchHistory;

    bool m_loading = false;
    bool m_detailsLoading = false;
    QString m_status;
    QString m_error;

    QVariantMap m_currentAnime;
    QVariantList m_currentEpisodes;
    QString m_episodeRange;
    bool m_currentAnimeInLibrary = false;
    int m_selectedEpisodeIndex = -1;
    QVariantMap m_selectedEpisode;

    bool m_releaseSheetOpen = false;
    QVariantList m_releases;
    QVariantList m_subQualities;
    QVariantList m_dubQualities;
    bool m_releasesLoading = false;
    QString m_releasesError;

    bool m_preparing = false;
    QString m_preparingTitle;
    QString m_preparingText;
    qreal m_preparingProgress = 0.0;
    QString m_preparingInfoHash;
    bool m_autoStreamBest = false;
    int m_autoStreamEpisodeIndex = -1;

    bool m_playerPlaying = false;
    bool m_playerPaused = false;
    bool m_playerBuffering = false;
    qint64 m_playerPositionMs = 0;
    qint64 m_playerDurationMs = 0;
    QString m_playerTitle;
    QString m_playerSubtitle;
    QString m_playerCoverUrl;
    int m_playingEpisodeId = 0;
    qint64 m_lastSavedPositionMs = -1;
    qint64 m_lastSavedDurationMs = -1;
    bool m_lastSavedWatched = false;

    QString m_preferredQuality = "1080p";
    bool m_wifiOnly = true;
    bool m_meteredBypassActive = false;
    bool m_seedAfterComplete = false;
    QString m_subtitleLanguage = "en";
    QString m_titleLanguage = "romaji";
    QString m_uiTheme = "omarchy";
    bool m_glassEffects = true;
    double m_glassOpacity = 0.42;
    qint64 m_imageCacheBytes = 0;
    double m_memoryUsageMb = 0.0;

    struct EpisodeMeta {
        QString animeTitle;
        int episodeNumber = 0;
        QString episodeTitle;
        QString coverUrl;
        QString remoteCoverUrl;
    };

    void applyCachedImages(const QSet<QString> &remoteUrls);
    void clearLocalImageUrls();
    void invalidateDownloadMeta();
    void prewarmArtwork(const QVariantList &items, bool includeBanners = false, int bannerLimit = 0);
    bool shouldEmitDownloads(const QVariantList &next) const;

    bool m_allowPreconnect = true;
    QSet<QString> m_autoPlayHashes;
    QSet<QString> m_streamOwnedHashes;
    QHash<QString, QString> m_hashReleaseLabels;
    QHash<QString, QString> m_lastSavedStates;
    QHash<QString, qint64> m_lastSavedBytes;
    QHash<int, EpisodeMeta> m_downloadMetaCache;
    MetadataService *m_metadata = nullptr;
    SourceAdapter *m_source = nullptr;
    Database *m_database = nullptr;
    ImageCache *m_imageCache = nullptr;
    TorrentEngine *m_torrent = nullptr;
    StreamServer *m_stream = nullptr;
    PlayerEngine *m_player = nullptr;
};
