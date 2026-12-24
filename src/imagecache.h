#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

class QNetworkReply;

// Standalone persistent disk cache for cover/banner artwork. Uses its own
// QNetworkAccessManager (never QQmlNetworkAccessManagerFactory, which stalls
// async QML Image loads on Qt 6.12.1), writes files atomically with QSaveFile,
// deduplicates in-flight URLs, caps concurrency, and batches update signals.
class ImageCache : public QObject {
    Q_OBJECT

public:
    explicit ImageCache(const QString &cacheDir = {}, qint64 maxBytes = 120LL * 1024 * 1024,
                        QObject *parent = nullptr);
    ~ImageCache() override;

    qint64 maxBytes() const { return m_maxBytes; }
    qint64 cacheBytes() const;

    // If the URL is already local (file://, qrc:/, etc.), returns it as-is.
    // If cached on disk, returns file:///... immediately. Otherwise queues a
    // single deduplicated download and returns an empty string so callers
    // never double-fetch through QML's Image loader.
    QString cachedUrl(const QString &remoteUrl);

    // Pre-warms a list of URLs without flooding the network queue.
    void prefetch(const QStringList &urls);

    // Synchronous disk path for a remote URL (empty if not yet cached).
    QString localPathFor(const QString &remoteUrl) const;

    // Clears pending retries and cancels active transfers.
    void clearPending();

    // Deletes cached artwork files atomically and resets in-memory lookup state.
    void clear();

    // Forces an LRU/mtime prune pass (also triggered lazily on startup).
    void pruneNow();

signals:
    void imagesUpdated(const QSet<QString> &remoteUrls);

private:
    static bool isLocalUrl(const QString &url);
    static bool isHttpUrl(const QString &url);
    static QString extensionFor(const QString &url, const QByteArray &contentType = {});
    QString findCachedPath(const QString &hashKey) const;
    QString targetPathFor(const QString &hashKey, const QString &ext) const;
    QString hashForUrl(const QString &url) const;

    void enqueue(const QString &remoteUrl);
    void pumpQueue();
    void startDownload(const QString &remoteUrl);
    void handleFinished(QNetworkReply *reply, const QString &remoteUrl, const QString &hashKey,
                        quint64 generation);
    void markUpdated(const QString &remoteUrl);
    void flushUpdates();
    void schedulePrune();
    void pruneCache();
    qint64 scanCacheBytes() const;

    QString m_cacheDir;
    qint64 m_maxBytes = 120LL * 1024 * 1024;
    mutable qint64 m_cachedBytes = -1;
    bool m_pruneScheduled = false;
    quint64 m_generation = 0;
    QNetworkAccessManager m_nam;
    QHash<QString, QString> m_pathCache; // remoteUrl -> local file path (never image bytes)
    QQueue<QString> m_queue;
    QSet<QString> m_queuedOrActive;
    QSet<QNetworkReply *> m_activeReplies;
    QHash<QString, int> m_retries;
    QSet<QString> m_failed;
    QSet<QString> m_pendingUpdated;
    QTimer m_batchTimer;
    static constexpr int kMaxConcurrent = 4;
    static constexpr int kTimeoutMs = 15000;
};
