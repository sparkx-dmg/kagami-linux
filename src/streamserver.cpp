// Stream server — local HTTP byte-range server with piece-aware streaming.
#include "streamserver.h"

#include <QAbstractSocket>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QTcpSocket>
#include <QUuid>
#include <algorithm>

namespace {

constexpr qint64 kChunkBytes = 64 * 1024;
constexpr qint64 kPrioritiseAheadBytes = 3 * 1024 * 1024;
constexpr qint64 kPrioritiseStepBytes = 1 * 1024 * 1024;
constexpr int kSocketBufferBytes = 128 * 1024;
constexpr int kMaxConcurrentStreams = 16;
constexpr int kWaitSweepIntervalMs = 2000;
constexpr int kFlushRetryDelayMs = 200;

} // namespace

struct StreamServer::Transfer {
    QTcpSocket *socket = nullptr;
    QFile file;
    QString fileId;
    QString filePath;
    QString infoHash;
    qint64 offset = 0;
    qint64 remaining = 0;
    qint64 lastPrioritisedOffset = -kPrioritiseStepBytes;
    qint64 waitStartedMs = 0;
    bool retryPending = false;
    bool finished = false;
};

StreamServer::StreamServer(QObject *parent) : QObject(parent) {
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = m_server.nextPendingConnection())
            handleConnection(socket);
    });
    m_waitTimer.setInterval(kWaitSweepIntervalMs);
    connect(&m_waitTimer, &QTimer::timeout, this, &StreamServer::checkWaitTimeouts);
}

StreamServer::~StreamServer() {
    stop();
}

void StreamServer::setTorrentCallbacks(RangeReadyCallback isReady, PrioritiseCallback prioritise) {
    m_isReady = std::move(isReady);
    m_prioritise = std::move(prioritise);
}

void StreamServer::setWaitTimeoutMs(int timeoutMs) {
    m_waitTimeoutMs = qMax(100, timeoutMs);
}

QString StreamServer::start() {
    if (m_server.isListening())
        return buildUrl({});

    m_token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!m_server.listen(QHostAddress::LocalHost, 0)) {
        qWarning() << "Stream server: cannot listen:" << m_server.errorString();
        return {};
    }
    const QString url = buildUrl({});
    emit started(url);
    return url;
}

void StreamServer::stop() {
    m_waitTimer.stop();
    m_server.close();
    const auto active = m_activeTransfers.values();
    m_activeTransfers.clear();
    m_waiting.clear();
    m_headerBuffers.clear();
    m_files.clear();
    for (const auto &transfer : active)
        finishTransfer(transfer, true);
    m_readBuffer.clear();
    m_readBuffer.squeeze();
    emit stopped();
}

QString StreamServer::registerFile(const QString &fileId, const QString &filePath) {
    if (!m_server.isListening() && start().isEmpty())
        return {};
    m_files.insert(fileId, Entry{filePath, {}, 0});
    return buildUrl(fileId);
}

QString StreamServer::registerTorrentFile(const QString &fileId, const QString &filePath,
                                          const QString &infoHash, qint64 expectedSize) {
    if (!m_server.isListening() && start().isEmpty())
        return {};
    m_files.insert(fileId, Entry{filePath, infoHash.toUpper(), expectedSize});
    return buildUrl(fileId);
}

void StreamServer::unregisterFile(const QString &fileId) {
    if (!m_files.contains(fileId))
        return;
    const Entry entry = m_files.take(fileId);
    QList<std::shared_ptr<Transfer>> toCancel;
    for (const auto &t : m_activeTransfers) {
        if (t && !t->finished && (t->fileId == fileId || (!entry.infoHash.isEmpty() && t->infoHash == entry.infoHash)))
            toCancel.append(t);
    }
    for (const auto &t : toCancel)
        finishTransfer(t, true);
    updateWaitTimer();
}

void StreamServer::cancelTorrentStreams(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    QList<std::shared_ptr<Transfer>> toCancel;
    if (m_waiting.contains(key))
        toCancel = m_waiting.take(key);
    for (const auto &t : m_activeTransfers) {
        if (t && !t->finished && t->infoHash == key && !toCancel.contains(t))
            toCancel.append(t);
    }
    for (const auto &t : toCancel)
        finishTransfer(t, true);
    updateWaitTimer();
}

QString StreamServer::buildUrl(const QString &fileId) const {
    if (!m_server.isListening())
        return {};
    QString url = QString("http://127.0.0.1:%1/%2/").arg(m_server.serverPort()).arg(m_token);
    if (!fileId.isEmpty())
        url += fileId;
    return url;
}

QByteArray StreamServer::contentTypeForPath(const QString &path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "mkv")
        return "video/x-matroska";
    if (ext == "webm")
        return "video/webm";
    if (ext == "avi")
        return "video/x-msvideo";
    return "video/mp4";
}

void StreamServer::enqueueWaiting(const std::shared_ptr<Transfer> &transfer) {
    if (!transfer || transfer->finished || transfer->infoHash.isEmpty())
        return;
    if (transfer->waitStartedMs == 0)
        transfer->waitStartedMs = QDateTime::currentMSecsSinceEpoch();
    auto &list = m_waiting[transfer->infoHash];
    if (!list.contains(transfer))
        list.append(transfer);
    updateWaitTimer();
}

void StreamServer::scheduleRetry(const std::shared_ptr<Transfer> &transfer) {
    if (!transfer || transfer->finished || transfer->retryPending)
        return;
    transfer->retryPending = true;
    std::weak_ptr<Transfer> weak = transfer;
    QTimer::singleShot(kFlushRetryDelayMs, this, [this, weak] {
        if (auto t = weak.lock()) {
            t->retryPending = false;
            if (!t->finished && t->socket)
                pumpTransfer(t);
        }
    });
}

void StreamServer::removeWaiting(QTcpSocket *socket) {
    if (m_waiting.isEmpty())
        return;
    for (auto it = m_waiting.begin(); it != m_waiting.end();) {
        auto &list = it.value();
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [socket](const std::shared_ptr<Transfer> &t) {
                                      return !t || t->socket == socket || t->finished;
                                  }),
                   list.end());
        if (list.isEmpty())
            it = m_waiting.erase(it);
        else
            ++it;
    }
    updateWaitTimer();
}

void StreamServer::updateWaitTimer() {
    if (!m_waiting.isEmpty() && !m_waitTimer.isActive())
        m_waitTimer.start();
    else if (m_waiting.isEmpty() && m_waitTimer.isActive())
        m_waitTimer.stop();
}

void StreamServer::checkWaitTimeouts() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QList<std::shared_ptr<Transfer>> timedOut;
    for (auto it = m_waiting.begin(); it != m_waiting.end();) {
        auto &list = it.value();
        for (const auto &t : list) {
            if (!t || t->finished)
                continue;
            if (t->waitStartedMs > 0 && now - t->waitStartedMs >= m_waitTimeoutMs)
                timedOut.append(t);
        }
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&](const std::shared_ptr<Transfer> &t) {
                                      return !t || t->finished || timedOut.contains(t);
                                  }),
                   list.end());
        if (list.isEmpty())
            it = m_waiting.erase(it);
        else
            ++it;
    }
    for (const auto &t : timedOut)
        finishTransfer(t, true);
    updateWaitTimer();
}

void StreamServer::finishTransfer(const std::shared_ptr<Transfer> &transfer, bool abortSocket) {
    if (!transfer)
        return;
    const bool alreadyFinished = transfer->finished;
    transfer->finished = true;
    transfer->remaining = 0;
    if (transfer->file.isOpen())
        transfer->file.close();
    transfer->file.setFileName({});
    transfer->fileId.clear();
    transfer->filePath.clear();
    transfer->infoHash.clear();
    QTcpSocket *socket = transfer->socket;
    transfer->socket = nullptr;
    if (socket) {
        m_activeTransfers.remove(socket);
        removeWaiting(socket);
        if (!alreadyFinished) {
            if (abortSocket) {
                socket->abort();
            } else {
                socket->flush();
                socket->disconnectFromHost();
            }
        }
    }
}

void StreamServer::notifyDataAvailable(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    if (!m_waiting.contains(key))
        return;
    const QList<std::shared_ptr<Transfer>> pending = m_waiting.take(key);
    updateWaitTimer();
    for (const auto &transfer : pending) {
        if (transfer && !transfer->finished && transfer->socket)
            pumpTransfer(transfer);
    }
}

void StreamServer::handleConnection(QTcpSocket *socket) {
    socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    socket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, kSocketBufferBytes);
    socket->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, kSocketBufferBytes);
    m_headerBuffers.insert(socket, {});
    connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
        m_headerBuffers.remove(socket);
        if (auto t = m_activeTransfers.take(socket)) {
            t->finished = true;
            t->remaining = 0;
            t->socket = nullptr;
            if (t->file.isOpen())
                t->file.close();
            t->file.setFileName({});
            t->fileId.clear();
            t->filePath.clear();
            t->infoHash.clear();
        }
        removeWaiting(socket);
        socket->deleteLater();
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
        if (!m_headerBuffers.contains(socket))
            return;
        QByteArray &buffer = m_headerBuffers[socket];
        buffer.append(socket->read(qMax<qint64>(1, 16385 - buffer.size())));
        const qsizetype end = buffer.indexOf("\r\n\r\n");
        if (end < 0) {
            if (buffer.size() > 16384) {
                m_headerBuffers.remove(socket);
                socket->write("HTTP/1.1 431 Request Header Fields Too Large\r\nConnection: close\r\n\r\n");
                socket->flush();
                socket->disconnectFromHost();
            }
            return;
        }
        const QByteArray rawHeaders = buffer.left(end);
        m_headerBuffers.remove(socket);
        handleRequest(socket, rawHeaders);
    });
}

void StreamServer::handleRequest(QTcpSocket *socket, const QByteArray &rawHeaders) {
    auto sendError = [socket](const char *statusLine, const QByteArray &extraHeaders = {}) {
        QByteArray resp("HTTP/1.1 ");
        resp += statusLine;
        resp += "\r\n";
        resp += extraHeaders;
        resp += "Connection: close\r\n\r\n";
        socket->write(resp);
        socket->flush();
        socket->disconnectFromHost();
    };

    const QList<QByteArray> lines = rawHeaders.split('\n');
    if (lines.isEmpty()) {
        sendError("400 Bad Request");
        return;
    }

    const QStringList parts = QString::fromUtf8(lines.first()).trimmed().split(' ', Qt::SkipEmptyParts);
    if (parts.size() < 2 || (parts[0] != "GET" && parts[0] != "HEAD")) {
        sendError("400 Bad Request");
        return;
    }
    const bool headOnly = (parts[0] == "HEAD");

    QString path = parts[1];
    const qsizetype qIdx = path.indexOf('?');
    if (qIdx >= 0)
        path = path.left(qIdx);
    if (path.startsWith('/'))
        path = path.mid(1);
    const QStringList segments = path.split('/', Qt::SkipEmptyParts);
    if (segments.size() < 2 || segments[0] != m_token) {
        sendError("403 Forbidden");
        return;
    }

    const QString fileId = segments[1];
    const auto fileIt = m_files.constFind(fileId);
    if (fileIt == m_files.constEnd() || fileIt.value().filePath.isEmpty()) {
        sendError("404 Not Found");
        return;
    }
    const Entry entry = fileIt.value();

    qint64 fileSize = entry.expectedSize;
    if (fileSize <= 0) {
        QFileInfo fi(entry.filePath);
        if (!fi.exists()) {
            sendError("404 Not Found");
            return;
        }
        fileSize = fi.size();
    } else if (entry.infoHash.isEmpty() && !QFileInfo::exists(entry.filePath)) {
        sendError("404 Not Found");
        return;
    }

    struct ByteRange {
        bool present = false;
        bool invalid = false;
        qint64 start = 0;
        qint64 end = 0;
    };

    auto parseByteRange = [](const QList<QByteArray> &lines, qint64 fileSize) -> ByteRange {
        ByteRange r;
        r.end = fileSize > 0 ? fileSize - 1 : 0;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            const QByteArray header = lines[i].trimmed();
            if (header.size() < 6 || qstrnicmp(header.constData(), "Range:", 6) != 0)
                continue;
            const QByteArray value = header.mid(6).trimmed();
            if (value.size() < 6 || qstrnicmp(value.constData(), "bytes=", 6) != 0)
                continue;
            r.present = true;
            const QByteArray spec = value.mid(6).split(',').first().trimmed();
            const qsizetype dash = spec.indexOf('-');
            if (dash < 0 || spec.indexOf('-', dash + 1) >= 0) {
                r.invalid = true;
                return r;
            }
            const QByteArray left = spec.left(dash).trimmed();
            const QByteArray right = spec.mid(dash + 1).trimmed();
            if (left.isEmpty() && !right.isEmpty()) {
                bool ok = false;
                const qint64 suffix = right.toLongLong(&ok);
                r.invalid = !ok || suffix <= 0;
                if (!r.invalid) {
                    r.start = qMax<qint64>(0, fileSize - suffix);
                    r.end = fileSize - 1;
                }
            } else if (!left.isEmpty()) {
                bool okStart = false;
                r.start = left.toLongLong(&okStart);
                if (!okStart || r.start < 0) {
                    r.invalid = true;
                } else if (right.isEmpty()) {
                    r.end = fileSize - 1;
                } else {
                    bool okEnd = false;
                    r.end = right.toLongLong(&okEnd);
                    r.invalid = !okEnd || r.end < 0;
                }
            } else {
                r.invalid = true;
            }
            break;
        }
        if (r.end >= fileSize)
            r.end = fileSize - 1;
        if (fileSize == 0 && r.present)
            r.invalid = true;
        else if (fileSize > 0 && (r.start < 0 || r.start > r.end || r.start >= fileSize))
            r.invalid = true;
        return r;
    };

    const ByteRange range = parseByteRange(lines, fileSize);
    if (range.invalid) {
        sendError("416 Range Not Satisfiable",
                  "Content-Range: bytes */" + QByteArray::number(fileSize) + "\r\n");
        return;
    }
    const bool hasRange = range.present;
    const qint64 rangeStart = range.start;
    const qint64 rangeEnd = range.end;

    const qint64 length = fileSize == 0 ? 0 : (rangeEnd - rangeStart + 1);
    QByteArray response;
    if (hasRange && fileSize > 0) {
        response += "HTTP/1.1 206 Partial Content\r\n";
        response += "Content-Range: bytes " + QByteArray::number(rangeStart) + "-"
                    + QByteArray::number(rangeEnd) + "/" + QByteArray::number(fileSize) + "\r\n";
    } else {
        response += "HTTP/1.1 200 OK\r\n";
    }
    response += "Accept-Ranges: bytes\r\n";
    response += "Content-Length: " + QByteArray::number(length) + "\r\n";
    response += "Content-Type: " + contentTypeForPath(entry.filePath) + "\r\n";
    response += "Connection: close\r\n\r\n";
    if (socket->write(response) < 0) {
        socket->abort();
        return;
    }
    socket->flush();

    if (headOnly || length == 0) {
        socket->disconnectFromHost();
        return;
    }

    // Cap concurrent localhost transfers by reaping the oldest dead/waiting stream.
    if (m_activeTransfers.size() >= kMaxConcurrentStreams) {
        std::shared_ptr<Transfer> oldest;
        for (const auto &t : m_activeTransfers) {
            if (!t)
                continue;
            if (!t->socket || t->socket->state() != QAbstractSocket::ConnectedState) {
                oldest = t;
                break;
            }
            if (!oldest || (t->waitStartedMs > 0 && (oldest->waitStartedMs == 0 || t->waitStartedMs < oldest->waitStartedMs)))
                oldest = t;
        }
        if (oldest)
            finishTransfer(oldest, true);
    }

    auto transfer = std::make_shared<Transfer>();
    transfer->socket = socket;
    transfer->fileId = fileId;
    transfer->filePath = entry.filePath;
    transfer->infoHash = entry.infoHash;
    transfer->offset = rangeStart;
    transfer->remaining = length;
    // Keep transfer alive for the full lifetime of the socket so backpressure
    // pauses (bytesToWrite >= 256 KiB) never drop the shared_ptr prematurely.
    m_activeTransfers.insert(socket, transfer);

    std::weak_ptr<Transfer> weakTransfer = transfer;
    connect(socket, &QTcpSocket::bytesWritten, this, [this, weakTransfer] {
        if (auto t = weakTransfer.lock())
            pumpTransfer(t);
    });

    pumpTransfer(transfer);
}

void StreamServer::pumpTransfer(const std::shared_ptr<Transfer> &transfer) {
    if (!transfer || transfer->finished || !transfer->socket)
        return;
    QTcpSocket *socket = transfer->socket;

    while (transfer->remaining > 0 && socket->bytesToWrite() < kChunkBytes * 4) {
        const qint64 toRead = qMin<qint64>(kChunkBytes, transfer->remaining);

        // If this file is actively downloading, wait asynchronously until the
        // pieces covering the next byte range are verified on disk.
        if (!transfer->infoHash.isEmpty() && m_isReady
            && !m_isReady(transfer->infoHash, transfer->offset, toRead)) {
            if (m_prioritise) {
                m_prioritise(transfer->infoHash, transfer->offset,
                             qMin<qint64>(kPrioritiseAheadBytes, transfer->remaining));
                transfer->lastPrioritisedOffset = transfer->offset;
            }
            enqueueWaiting(transfer);
            return;
        }

        // Proactively keep the next 3 MiB prioritised ahead of the read cursor.
        if (!transfer->infoHash.isEmpty() && m_prioritise
            && transfer->offset - transfer->lastPrioritisedOffset >= kPrioritiseStepBytes) {
            m_prioritise(transfer->infoHash, transfer->offset,
                         qMin<qint64>(kPrioritiseAheadBytes, transfer->remaining));
            transfer->lastPrioritisedOffset = transfer->offset;
        }

        if (!transfer->file.isOpen()) {
            transfer->file.setFileName(transfer->filePath);
            if (!transfer->file.open(QIODevice::ReadOnly)) {
                if (!transfer->infoHash.isEmpty()) {
                    enqueueWaiting(transfer);
                    scheduleRetry(transfer);
                    return;
                }
                finishTransfer(transfer, false);
                return;
            }
        }

        if (!transfer->file.seek(transfer->offset)) {
            if (!transfer->infoHash.isEmpty()) {
                transfer->file.close();
                enqueueWaiting(transfer);
                scheduleRetry(transfer);
                return;
            }
            finishTransfer(transfer, false);
            return;
        }

        if (m_readBuffer.size() < kChunkBytes)
            m_readBuffer.resize(static_cast<qsizetype>(kChunkBytes));
        const qint64 bytesRead = transfer->file.read(m_readBuffer.data(), toRead);
        if (bytesRead <= 0) {
            if (!transfer->infoHash.isEmpty()) {
                // Close and reopen on retry so freshly flushed libtorrent data is visible.
                transfer->file.close();
                enqueueWaiting(transfer);
                scheduleRetry(transfer);
                return;
            }
            transfer->remaining = 0;
            break;
        }

        transfer->waitStartedMs = 0;
        const qint64 written = socket->write(m_readBuffer.constData(), bytesRead);
        if (written < 0 || written != bytesRead) {
            finishTransfer(transfer, true);
            return;
        }
        transfer->offset += bytesRead;
        transfer->remaining -= bytesRead;
        if (bytesRead < toRead && !transfer->infoHash.isEmpty())
            transfer->file.close();
    }

    if (transfer->remaining <= 0)
        finishTransfer(transfer, false);
}
