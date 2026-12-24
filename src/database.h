#pragma once

#include <QHash>
#include <QObject>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

// SQLite-backed local library, metadata cache, watch progress, history,
// downloads, search history, and settings.
class Database : public QObject {
    Q_OBJECT

public:
    struct Anime {
        int anilistId = 0;
        QString titleRomaji;
        QString titleEnglish;
        QString nativeTitle;
        QStringList synonyms;
        QString coverUrl;
        QString coverPath;
        QString bannerUrl;
        QString synopsis;
        QStringList genres;
        int seasonYear = 0;
        int episodeCount = 0;
        int averageScore = 0;
        int popularity = 0;
        bool inLibrary = false;
        QString updatedAt;
    };

    struct Episode {
        int id = 0;
        int animeId = 0;
        int number = 0;
        QString title;
    };

    struct File {
        int id = 0;
        int episodeId = 0;
        QString infoHash;
        int fileIndex = 0;
        QString path;
        QString state; // queued, fetching_metadata, downloading, paused, completed, stalled, failed
        qint64 bytesDone = 0;
        qint64 bytesTotal = 0;
    };

    struct Progress {
        int episodeId = 0;
        qint64 positionMs = 0;
        qint64 durationMs = 0;
        bool watched = false;
        QString updatedAt;
    };

    struct HistoryEntry {
        int episodeId = 0;
        int animeId = 0;
        QString titleRomaji;
        QString titleEnglish;
        QString coverUrl;
        int episodeNumber = 0;
        QString episodeTitle;
        qint64 positionMs = 0;
        qint64 durationMs = 0;
        bool watched = false;
        QString updatedAt;
    };

    explicit Database(QObject *parent = nullptr);
    ~Database() override;

    bool open(const QString &path);
    void close();
    void shrinkMemory();
    bool isOpen() const { return m_db.isOpen(); }
    QString path() const { return m_path; }

    // ---- Anime cache & library ----
    // Upsert metadata without wiping an existing in_library flag unless requested.
    bool upsertAnime(const Anime &anime, bool preserveLibraryFlag = true);
    bool setInLibrary(int anilistId, bool saved);
    QVector<Anime> allAnime() const;
    QVector<Anime> libraryAnime() const;
    Anime animeByAnilistId(int anilistId) const;

    // ---- Home feed cache ----
    bool saveFeedCache(const QString &key, const QString &json);
    QString loadFeedCache(const QString &key) const;

    // ---- Episodes ----
    bool upsertEpisode(Episode &episode);
    bool ensureEpisodes(int animeId, int count, const QString &titleTemplate);
    QVector<Episode> episodesForAnime(int animeId) const;
    Episode episodeById(int id) const;

    // ---- Files / downloads ----
    bool upsertFile(File &file);
    QVector<File> allFiles() const;
    File fileByInfoHash(const QString &infoHash) const;
    bool updateFileState(const QString &infoHash, const QString &state,
                         qint64 bytesDone = -1, qint64 bytesTotal = -1);
    bool removeFileByInfoHash(const QString &infoHash);

    // ---- Progress & history helpers ----
    QHash<int, Progress> progressForAnime(int animeId) const;
    QHash<int, QVector<File>> filesForAnime(int animeId) const;
    bool upsertProgress(const Progress &progress);
    Progress progressForEpisode(int episodeId) const;
    bool markWatched(int episodeId, bool watched);
    bool removeProgress(int episodeId);
    QVector<HistoryEntry> continueWatching(int limit = 20) const;
    QVector<HistoryEntry> watchHistory(int limit = 100) const;

    // ---- Recent searches ----
    bool addSearchQuery(const QString &query);
    QStringList recentSearches(int limit = 12) const;
    bool clearSearchHistory();

    // ---- Settings ----
    bool setSetting(const QString &key, const QString &value);
    QString setting(const QString &key, const QString &fallback = {}) const;

private:
    bool execRaw(const QString &sql) const;
    bool createTables();
    bool migrate();
    bool hasColumn(const QString &table, const QString &column) const;
    Anime readAnime(class QSqlQuery &q) const;

    QSqlDatabase m_db;
    QString m_path;
    QString m_connectionName;
};
