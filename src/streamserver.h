#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTimer>
#include <functional>
#include <memory>

class QTcpSocket;

// Local HTTP byte-range server bound strictly to 127.0.0.1 with a per-session
// random token. Streams completed files in 64 KiB chunks and waits
// asynchronously on missing BitTorrent pieces for stream-while-downloading.
class StreamServer : public QObject {
    Q_OBJECT

public:
    using RangeReadyCallback = std::function<bool(const QString &infoHash, qint64 offset, qint64 length)>;
    using PrioritiseCallback = std::function<void(const QString &infoHash, qint64 offset, qint64 length)>;

    explicit StreamServer(QObject *parent = nullptr);
    ~StreamServer() override;

    bool isRunning() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString token() const { return m_token; }

    QString start();
    void stop();

    void setTorrentCallbacks(RangeReadyCallback isReady, PrioritiseCallback prioritise);
    void setWaitTimeoutMs(int timeoutMs);
    QString registerFile(const QString &fileId, const QString &filePath);
    QString registerTorrentFile(const QString &fileId, const QString &filePath,
                                const QString &infoHash, qint64 expectedSize);
    void unregisterFile(const QString &fileId);
    void notifyDataAvailable(const QString &infoHash);
    void cancelTorrentStreams(const QString &infoHash);

signals:
    void started(const QString &baseUrl);
    void stopped();

private:
    struct Entry {
        QString filePath;
        QString infoHash;
        qint64 expectedSize = 0;
    };

    struct Transfer;

    QString buildUrl(const QString &fileId) const;
    void handleConnection(QTcpSocket *socket);
    void handleRequest(QTcpSocket *socket, const QByteArray &rawHeaders);
    void pumpTransfer(const std::shared_ptr<Transfer> &transfer);
    void finishTransfer(const std::shared_ptr<Transfer> &transfer, bool abortSocket = false);
    void enqueueWaiting(const std::shared_ptr<Transfer> &transfer);
    void scheduleRetry(const std::shared_ptr<Transfer> &transfer);
    void removeWaiting(QTcpSocket *socket);
    void checkWaitTimeouts();
    void updateWaitTimer();
    static QByteArray contentTypeForPath(const QString &path);

    QTcpServer m_server;
    QTimer m_waitTimer;
    int m_waitTimeoutMs = 60000;
    QString m_token;
    QByteArray m_readBuffer;
    QHash<QString, Entry> m_files;
    QHash<QTcpSocket *, QByteArray> m_headerBuffers;
    QHash<QTcpSocket *, std::shared_ptr<Transfer>> m_activeTransfers;
    QHash<QString, QList<std::shared_ptr<Transfer>>> m_waiting;
    RangeReadyCallback m_isReady;
    PrioritiseCallback m_prioritise;
};
