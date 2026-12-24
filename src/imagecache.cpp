// ImageCache — standalone atomic disk cache for anime artwork.
#include "imagecache.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFileInfoList>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace {

constexpr qint64 kMinImageBytes = 64;
constexpr qint64 kMaxImageBytes = 6LL * 1024 * 1024;
constexpr int kBatchIntervalMs = 150;
constexpr int kMaxRetries = 1;
constexpr int kMaxQueueSize = 96;
constexpr int kMaxPathCacheEntries = 512;
constexpr int kMaxFailedEntries = 256;

QString defaultCacheDir() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    return base.isEmpty() ? QDir::tempPath() + "/kagami/images" : base + "/images";
}

bool isRejectedContentType(const QByteArray &contentType) {
    if (contentType.isEmpty())
        return false;
    const QByteArray ct = contentType.toLower();
    return ct.contains("text/html") || ct.contains("text/plain") || ct.contains("application/json");
}

} // namespace

ImageCache::ImageCache(const QString &cacheDir, qint64 maxBytes, QObject *parent)
    : QObject(parent),
      m_cacheDir(cacheDir.isEmpty() ? defaultCacheDir() : cacheDir),
      m_maxBytes(maxBytes) {
    QDir().mkpath(m_cacheDir);

    m_batchTimer.setSingleShot(true);
    m_batchTimer.setInterval(kBatchIntervalMs);
    connect(&m_batchTimer, &QTimer::timeout, this, &ImageCache::flushUpdates);

    // Lazy startup prune so constructor stays instant.
    schedulePrune();
}

ImageCache::~ImageCache() {
    clearPending();
}

bool ImageCache::isLocalUrl(const QString &url) {
    return url.startsWith("file://", Qt::CaseInsensitive)
           || url.startsWith("qrc:/", Qt::CaseInsensitive)
           || url.startsWith(":/");
}

bool ImageCache::isHttpUrl(const QString &url) {
    return url.startsWith("https://", Qt::CaseInsensitive)
           || url.startsWith("http://", Qt::CaseInsensitive);
}

QString ImageCache::hashForUrl(const QString &url) const {
    return QString::fromLatin1(
        QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString ImageCache::extensionFor(const QString &url, const QByteArray &contentType) {
    const QByteArray ct = contentType.toLower();
    if (ct.contains("image/png"))
        return QStringLiteral("png");
    if (ct.contains("image/webp"))
        return QStringLiteral("webp");
    if (ct.contains("image/avif"))
        return QStringLiteral("avif");
    if (ct.contains("image/gif"))
        return QStringLiteral("gif");
    if (ct.contains("image/jpeg") || ct.contains("image/jpg"))
        return QStringLiteral("jpg");

    const QString suffix = QFileInfo(QUrl(url).path()).suffix().toLower();
    if (suffix == "png" || suffix == "webp" || suffix == "avif" || suffix == "gif" || suffix == "jpg" || suffix == "jpeg")
        return (suffix == "jpeg") ? QStringLiteral("jpg") : suffix;
    return QStringLiteral("img");
}

QString ImageCache::targetPathFor(const QString &hashKey, const QString &ext) const {
    return m_cacheDir + "/" + hashKey + "." + ext;
}

QString ImageCache::findCachedPath(const QString &hashKey) const {
    static const QStringList exts = {"jpg", "png", "webp", "avif", "gif", "img"};
    for (const QString &ext : exts) {
        const QString p = targetPathFor(hashKey, ext);
        const QFileInfo fi(p);
        if (fi.exists() && fi.size() >= kMinImageBytes)
            return p;
    }
    return {};
}

QString ImageCache::localPathFor(const QString &remoteUrl) const {
    const QString trimmed = remoteUrl.trimmed();
    if (trimmed.isEmpty())
        return {};
    if (isLocalUrl(trimmed))
        return trimmed.startsWith("file://", Qt::CaseInsensitive) ? QUrl(trimmed).toLocalFile() : trimmed;
    if (!isHttpUrl(trimmed))
        return {};
    const auto it = m_pathCache.constFind(trimmed);
    if (it != m_pathCache.constEnd()) {
        const QFileInfo fi(it.value());
        return (fi.exists() && fi.size() >= kMinImageBytes) ? it.value() : QString();
    }
    return findCachedPath(hashForUrl(trimmed));
}

QString ImageCache::cachedUrl(const QString &remoteUrl) {
    const QString trimmed = remoteUrl.trimmed();
    if (trimmed.isEmpty())
        return {};
    if (isLocalUrl(trimmed) || !isHttpUrl(trimmed))
        return trimmed;

    const auto it = m_pathCache.constFind(trimmed);
    if (it != m_pathCache.constEnd()) {
        const QFileInfo fi(it.value());
        if (fi.exists() && fi.size() >= kMinImageBytes)
            return QUrl::fromLocalFile(it.value()).toString();
        m_pathCache.erase(it);
    }

    const QString diskPath = findCachedPath(hashForUrl(trimmed));
    if (!diskPath.isEmpty()) {
        if (m_pathCache.size() >= kMaxPathCacheEntries)
            m_pathCache.clear();
        m_pathCache.insert(trimmed, diskPath);
        return QUrl::fromLocalFile(diskPath).toString();
    }

    if (!m_failed.contains(trimmed))
        enqueue(trimmed);
    return {};
}

void ImageCache::prefetch(const QStringList &urls) {
    for (const QString &u : urls)
        cachedUrl(u);
}

void ImageCache::clearPending() {
    ++m_generation;
    m_queue.clear();
    m_batchTimer.stop();
    m_pendingUpdated.clear();
    const QSet<QNetworkReply *> active = std::move(m_activeReplies);
    m_activeReplies.clear();
    for (QNetworkReply *reply : active) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    m_queuedOrActive.clear();
    m_retries.clear();
}

qint64 ImageCache::scanCacheBytes() const {
    QDir dir(m_cacheDir);
    if (!dir.exists())
        return 0;
    qint64 total = 0;
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : entries)
        total += fi.size();
    return total;
}

qint64 ImageCache::cacheBytes() const {
    if (m_cachedBytes < 0)
        m_cachedBytes = scanCacheBytes();
    return m_cachedBytes;
}

void ImageCache::clear() {
    clearPending();
    m_pathCache.clear();
    m_pathCache.squeeze();
    m_failed.clear();
    m_failed.squeeze();
    QDir dir(m_cacheDir);
    if (dir.exists()) {
        const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : entries)
            QFile::remove(fi.absoluteFilePath());
    }
    m_cachedBytes = 0;
}

void ImageCache::schedulePrune() {
    if (m_pruneScheduled || m_maxBytes <= 0)
        return;
    m_pruneScheduled = true;
    QTimer::singleShot(1500, this, &ImageCache::pruneCache);
}

void ImageCache::pruneNow() {
    pruneCache();
}

void ImageCache::enqueue(const QString &remoteUrl) {
    if (m_queuedOrActive.contains(remoteUrl) || m_queue.size() >= kMaxQueueSize)
        return;
    m_queuedOrActive.insert(remoteUrl);
    m_queue.enqueue(remoteUrl);
    pumpQueue();
}

void ImageCache::pumpQueue() {
    while (m_activeReplies.size() < kMaxConcurrent && !m_queue.isEmpty()) {
        const QString url = m_queue.dequeue();
        startDownload(url);
    }
}

void ImageCache::startDownload(const QString &remoteUrl) {
    const QString hashKey = hashForUrl(remoteUrl);
    const QString diskPath = findCachedPath(hashKey);
    if (!diskPath.isEmpty()) {
        if (m_pathCache.size() >= kMaxPathCacheEntries)
            m_pathCache.clear();
        m_pathCache.insert(remoteUrl, diskPath);
        m_queuedOrActive.remove(remoteUrl);
        markUpdated(remoteUrl);
        pumpQueue();
        return;
    }

    QNetworkRequest req{QUrl(remoteUrl)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    req.setTransferTimeout(kTimeoutMs);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kagami/0.1 (Omarchy Linux)"));
    req.setRawHeader("Accept", "image/avif,image/webp,image/png,image/jpeg,*/*;q=0.5");

    const quint64 gen = m_generation;
    QNetworkReply *reply = m_nam.get(req);
    reply->setReadBufferSize(256 * 1024);
    m_activeReplies.insert(reply);

    connect(reply, &QNetworkReply::metaDataChanged, this, [reply] {
        if (isRejectedContentType(reply->header(QNetworkRequest::ContentTypeHeader).toByteArray())) {
            reply->abort();
            return;
        }
        bool ok = false;
        const qint64 contentLen = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong(&ok);
        if (ok && contentLen > kMaxImageBytes)
            reply->abort();
    });

    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaxImageBytes || (total > 0 && total > kMaxImageBytes))
            reply->abort();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, remoteUrl, hashKey, gen] {
        handleFinished(reply, remoteUrl, hashKey, gen);
    });
}

void ImageCache::handleFinished(QNetworkReply *reply, const QString &remoteUrl,
                                const QString &hashKey, quint64 generation) {
    m_activeReplies.remove(reply);
    reply->deleteLater();
    if (generation != m_generation)
        return;

    const QNetworkReply::NetworkError err = reply->error();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
    QByteArray data;
    if (err == QNetworkReply::NoError && httpStatus >= 200 && httpStatus < 300
        && !isRejectedContentType(contentType)) {
        data = reply->read(kMaxImageBytes + 1);
    }

    bool stored = false;
    if (!data.isEmpty() && data.size() >= kMinImageBytes && data.size() <= kMaxImageBytes) {
        const QByteArray prefix = data.left(16).toLower();
        const bool looksHtml = prefix.contains("<!doctype") || prefix.contains("<html");
        if (!looksHtml) {
            QDir().mkpath(m_cacheDir);
            const QString ext = extensionFor(remoteUrl, contentType);
            const QString path = targetPathFor(hashKey, ext);
            const qint64 prevSize = QFileInfo(path).size();
            QSaveFile file(path);
            file.setDirectWriteFallback(false);
            if (file.open(QIODevice::WriteOnly)
                && file.write(data) == data.size()
                && file.commit()) {
                if (m_pathCache.size() >= kMaxPathCacheEntries)
                    m_pathCache.clear();
                m_pathCache.insert(remoteUrl, path);
                m_retries.remove(remoteUrl);
                if (m_cachedBytes >= 0) {
                    m_cachedBytes = qMax<qint64>(0, m_cachedBytes - qMax<qint64>(0, prevSize)) + data.size();
                    if (m_maxBytes > 0 && m_cachedBytes > m_maxBytes)
                        schedulePrune();
                }
                stored = true;
            }
        }
    }
    data.clear();
    data.squeeze();

    if (stored) {
        m_queuedOrActive.remove(remoteUrl);
        markUpdated(remoteUrl);
    } else {
        const bool transient = (err == QNetworkReply::TimeoutError
                                || err == QNetworkReply::RemoteHostClosedError
                                || err == QNetworkReply::TemporaryNetworkFailureError
                                || err == QNetworkReply::NetworkSessionFailedError
                                || httpStatus == 429 || httpStatus >= 500);
        const int tried = m_retries.value(remoteUrl, 0);
        if (transient && tried < kMaxRetries) {
            m_retries.insert(remoteUrl, tried + 1);
            QTimer::singleShot(600, this, [this, remoteUrl, generation] {
                if (generation != m_generation || !m_queuedOrActive.contains(remoteUrl))
                    return;
                m_queue.enqueue(remoteUrl);
                pumpQueue();
            });
            pumpQueue();
            return;
        }
        m_queuedOrActive.remove(remoteUrl);
        if (m_failed.size() >= kMaxFailedEntries)
            m_failed.clear();
        m_failed.insert(remoteUrl);
    }

    pumpQueue();
}

void ImageCache::markUpdated(const QString &remoteUrl) {
    m_pendingUpdated.insert(remoteUrl);
    if (!m_batchTimer.isActive())
        m_batchTimer.start();
}

void ImageCache::flushUpdates() {
    if (m_pendingUpdated.isEmpty())
        return;
    const QSet<QString> batch = std::move(m_pendingUpdated);
    m_pendingUpdated.clear();
    emit imagesUpdated(batch);
}

void ImageCache::pruneCache() {
    m_pruneScheduled = false;
    if (m_maxBytes <= 0)
        return;
    QDir dir(m_cacheDir);
    if (!dir.exists()) {
        m_cachedBytes = 0;
        return;
    }
    QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    qint64 total = 0;
    for (const QFileInfo &fi : entries)
        total += fi.size();
    if (total <= m_maxBytes) {
        m_cachedBytes = total;
        return;
    }

    std::sort(entries.begin(), entries.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() < b.lastModified();
    });
    for (const QFileInfo &fi : entries) {
        if (total <= m_maxBytes)
            break;
        const qint64 sz = fi.size();
        const QString absPath = fi.absoluteFilePath();
        if (QFile::remove(absPath)) {
            total -= sz;
            for (auto it = m_pathCache.begin(); it != m_pathCache.end();) {
                if (it.value() == absPath)
                    it = m_pathCache.erase(it);
                else
                    ++it;
            }
        }
    }
    m_cachedBytes = qMax<qint64>(0, total);
}
