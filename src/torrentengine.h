#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <memory>

// BitTorrent engine built on libtorrent-rasterbar when available. Supports
// magnet links, batch single-file selection, resume data persistence, path
// sanitization, and byte-range piece prioritization for stream-while-downloading.
class TorrentEngine : public QObject {
    Q_OBJECT

public:
    struct DownloadStatus {
        QString infoHash;
        QString name;
        QString filePath;
        QString state; // queued, fetching_metadata, downloading, paused, completed, stalled, failed
        qreal progress = 0;
        qreal bufferProgress = 0;
        qint64 bytesDone = 0;
        qint64 bytesTotal = 0;
        int peers = 0;
        int seeders = 0;
        qreal downloadRate = 0;
        qreal uploadRate = 0;
        bool hasMetadata = false;
        bool bufferReady = false;
        QString error;
    };

    explicit TorrentEngine(QObject *parent = nullptr);
    ~TorrentEngine() override;

    bool isAvailable() const { return m_available; }
    QString unavailableReason() const { return m_unavailableReason; }

    void configure(const QString &downloadDir, const QString &resumeDir);
    void setSeedAfterComplete(bool seed);
    Q_INVOKABLE void setWifiPaused(bool paused);
    void loadResumeFiles();

    // Start (or resume) downloading a magnet link. For batch torrents, selects
    // the video file matching desiredEpisode (or the largest video file).
    Q_INVOKABLE void add(const QString &magnetLink, int desiredEpisode = 0,
                       const QString &displayName = {});
    Q_INVOKABLE void pause(const QString &infoHash);
    Q_INVOKABLE void resume(const QString &infoHash);
    Q_INVOKABLE void remove(const QString &infoHash, bool deleteFiles = false);
    Q_INVOKABLE void reprioritiseForStream(const QString &infoHash);

    // Raise priority/deadline of pieces covering [offset, offset + length) in
    // the chosen video file so streaming and seeking start immediately.
    void prioritise(const QString &infoHash, qint64 offset, qint64 length);
    bool haveByteRange(const QString &infoHash, qint64 offset, qint64 length) const;
    qreal bufferProgress(const QString &infoHash) const;
    bool isInitialBufferReady(const QString &infoHash) const;
    bool isFileComplete(const QString &infoHash) const;

    DownloadStatus status(const QString &infoHash) const;
    QVariantList allStatuses() const;

    static QString extractInfoHash(const QString &magnetLink);
    static QString sanitizeRelativePath(const QString &rawPath);

signals:
    void statusChanged(const TorrentEngine::DownloadStatus &status);
    void metadataReady(const QString &infoHash, const QString &filePath, qint64 fileSize);
    void pieceAvailable(const QString &infoHash);
    void errorOccurred(const QString &infoHash, const QString &message);

private:
    bool m_available = false;
    QString m_unavailableReason;
    QString m_downloadDir;
    QString m_resumeDir;
    bool m_seedAfterComplete = false;
    bool m_wifiPaused = false;
    QHash<QString, DownloadStatus> m_downloads;

#ifdef HAVE_LIBTORRENT
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    void processAlerts();
    void pollUpdates();
    void saveAllResumeData(bool waitForFlush);
    void writeResumeFile(const QString &infoHash, const QByteArray &data);
    void configureSelectedFile(const QString &infoHash);
    void prioritiseInitialPieces(const QString &infoHash);
    void shiftToSequentialStreaming(const QString &infoHash);
    qreal computeBufferProgress(const QString &infoHash) const;
    void startIdleAwareTimers();
    void stopTimersIfIdle();
    void updatePollInterval();
#endif
};
