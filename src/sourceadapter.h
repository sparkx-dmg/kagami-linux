#pragma once

#include <QDomElement>
#include <QElapsedTimer>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class QNetworkReply;

// Source adapter: searches Nyaa.si's RSS feed across sanitized alternate titles
// (or a user-supplied manual query), retries transient network errors with
// backoff, filters out wrong seasons/movies/batches/unseeded items in auto mode,
// and ranks releases by match confidence, preferred resolution, trusted flag,
// and seeders.
class SourceAdapter : public QObject {
    Q_OBJECT

public:
    struct Release {
        QString title;
        QString group;
        QString animeTitle;
        int season = 1;
        bool hasExplicitSeason = false;
        int episode = 0;
        int episodeEnd = 0; // non-zero when release is a range like 1100-1104 or 01-10
        bool isBatch = false;
        bool isSpecialOrMovie = false;
        QString resolution;
        QString sizeText;
        qint64 size = 0;
        int seeders = 0;
        int leechers = 0;
        bool trusted = false;
        bool hasSub = true;
        bool hasDub = false;
        bool dualAudio = false;
        QString audioLabel = QStringLiteral("Sub");
        QString infoHash;
        QString magnetLink;
        qreal confidence = 0;
    };

    explicit SourceAdapter(QObject *parent = nullptr);
    ~SourceAdapter() override;

    Q_INVOKABLE void search(const QStringList &titles, int episode,
                            const QString &preferredResolution = "1080p");
    Q_INVOKABLE void searchManual(const QString &rawQuery, int episode = 0,
                                  const QString &preferredResolution = "1080p");
    Q_INVOKABLE void preconnect();
    Q_INVOKABLE void cancel();

    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    static Release parseReleaseName(const QString &name);
    static int extractExpectedSeason(const QStringList &titles);
    static qint64 parseSizeBytes(const QString &text);
    static QString buildMagnetLink(const QString &infoHash, const QString &displayName);
    static QString sanitizeSearchQuery(const QString &raw);
    static QStringList buildSearchQueries(const QStringList &titles, int episode);
    static qreal scoreMatch(const Release &release, const QStringList &titles, int episode);
    static QVariantList parseRssFeed(const QByteArray &xml, const QStringList &titles,
                                     int episode, const QString &preferredResolution,
                                     QString *errorOut = nullptr);
    static QVariantList parseRssFeedManual(const QByteArray &xml, const QString &rawQuery,
                                           int episode, const QString &preferredResolution,
                                           QString *errorOut = nullptr);

signals:
    void releasesFound(const QVariantList &releases, const QString &error);
    void loadingChanged();
    void errorChanged();

private:
    struct CacheEntry {
        QVariantList results;
        qint64 storedAtMs = 0;
        quint64 order = 0;
    };

    struct InFlightRequest {
        QString query;
        int retries = 0;
    };

    void setLoading(bool loading);
    void setError(const QString &error);
    void abortInFlight();
    void launchQuery(const QString &query, int retries);
    void handleReply(QNetworkReply *reply, quint64 generation);
    void scheduleRetry(const QString &query, int retries, int delayMs);
    void maybeFinishOrWait();
    bool hasStrongResults() const;
    bool hasPreferredSubResult() const;
    void finishMerged();
    void pruneCache(qint64 nowMs, bool evictForInsert = false);
    bool lookupCache(const QString &key, QVariantList *outResults);
    void storeCache(const QString &key, const QVariantList &results);
    static QString makeCacheKey(const QStringList &titles, int episode,
                                const QString &preferredResolution);
    static QVariantList capReleases(QVariantList sorted);

    static int resolutionRank(const QString &resolution, const QString &preferred);
    static void sortReleases(QVariantList &list, const QString &preferredResolution);
    static Release parseItem(const QDomElement &item);
    static QVariantList parseRssFeedImpl(const QByteArray &xml, const QStringList &titles,
                                         int episode, const QString &preferredResolution,
                                         bool manualMode, QString *errorOut);

    QNetworkAccessManager m_network;
    QHash<QNetworkReply *, InFlightRequest> m_inFlight;
    QSet<QTimer *> m_retryTimers;
    QTimer m_finishGraceTimer;
    QElapsedTimer m_clock;
    qint64 m_lastPreconnectMs = -1;
    quint64 m_generation = 0;
    quint64 m_cacheSeq = 0;
    QHash<QString, CacheEntry> m_cache;

    bool m_loading = false;
    QString m_error;
    bool m_manualMode = false;
    QStringList m_originalTitles;
    QStringList m_pendingQueries;
    QString m_currentCacheKey;
    int m_nextQueryIndex = 0;
    int m_pendingEpisode = 0;
    QString m_pendingPreferredResolution = "1080p";
    QHash<QString, QVariantMap> m_mergedByHash;
    QString m_lastError;
};
