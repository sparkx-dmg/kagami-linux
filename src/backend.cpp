// Backend — coordinates metadata, source, torrent, stream, player, database.
#include "backend.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInformation>
#include <QPixmapCache>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <functional>

#include "database.h"
#include "imagecache.h"
#include "metadata.h"
#include "mpvitem.h"
#include "playerengine.h"
#include "sourceadapter.h"
#include "streamserver.h"
#include "torrentengine.h"

namespace {

constexpr int kMaxFeedItems = 24;
constexpr int kMaxSearchResults = 40;
constexpr int kMaxSynopsisChars = 1200;

QString normalizeUiTheme(const QString &raw) {
    const QString id = raw.trimmed().toLower();
    if (id == "graphite" || id == "silver" || id == "porcelain" || id == "linen")
        return id;
    // Migrate legacy theme IDs gracefully so existing DBs never break.
    if (id == "obsidian" || id == "aurora")
        return QStringLiteral("graphite");
    if (id == "sakura")
        return QStringLiteral("linen");
    if (id == "frost")
        return QStringLiteral("porcelain");
    return QStringLiteral("omarchy");
}

QString truncateSynopsis(const QString &text) {
    if (text.size() <= kMaxSynopsisChars)
        return text;
    int cut = text.lastIndexOf(QChar(' '), kMaxSynopsisChars);
    if (cut < kMaxSynopsisChars / 2)
        cut = kMaxSynopsisChars;
    return text.left(cut).trimmed() + QStringLiteral("…");
}

QString resolveImageUrl(ImageCache *cache, const QString &remote, bool prefetch) {
    if (!cache || remote.isEmpty())
        return {};
    if (prefetch)
        return cache->cachedUrl(remote);
    const QString p = cache->localPathFor(remote);
    if (p.isEmpty())
        return {};
    if (p.startsWith(QLatin1String("qrc:/"), Qt::CaseInsensitive)
        || p.startsWith(QLatin1String(":/"))
        || p.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        return p;
    }
    return QUrl::fromLocalFile(p).toString();
}

void storeCappedFeed(QVariantList &target, QJsonArray *cacheOut, const QVariantList &source,
                     int limit, const std::function<QVariantMap(const QVariantMap &)> &decorate) {
    target.clear();
    const int n = qMin<int>(source.size(), limit);
    target.reserve(n);
    for (int i = 0; i < n; ++i) {
        QVariantMap raw = source[i].toMap();
        if (raw.contains("synopsis"))
            raw["synopsis"] = truncateSynopsis(raw.value("synopsis").toString());
        target << decorate(raw);
        if (cacheOut)
            cacheOut->append(QJsonObject::fromVariantMap(raw));
    }
}

bool updateListImageUrls(QVariantList &list, const QSet<QString> &remoteUrls, bool hasBanner,
                         ImageCache *cache, bool clearOnly) {
    bool touched = false;
    for (int i = 0; i < list.size(); ++i) {
        QVariantMap m = list[i].toMap();
        bool rowTouched = false;
        if (clearOnly) {
            if (!m.value("localCoverUrl").toString().isEmpty()) {
                m["localCoverUrl"] = QString();
                rowTouched = true;
            }
            if (!m.value("localBannerUrl").toString().isEmpty()) {
                m["localBannerUrl"] = QString();
                rowTouched = true;
            }
        } else {
            const QString remoteCover = m.value("remoteCoverUrl", m.value("coverUrl")).toString();
            if (!remoteCover.isEmpty() && remoteUrls.contains(remoteCover)) {
                const QString local = resolveImageUrl(cache, remoteCover, false);
                if (!local.isEmpty() && m.value("localCoverUrl").toString() != local) {
                    m["localCoverUrl"] = local;
                    rowTouched = true;
                }
            }
            if (hasBanner) {
                const QString remoteBanner = m.value("remoteBannerUrl", m.value("bannerUrl")).toString();
                if (!remoteBanner.isEmpty() && remoteUrls.contains(remoteBanner)) {
                    const QString local = resolveImageUrl(cache, remoteBanner, false);
                    if (!local.isEmpty() && m.value("localBannerUrl").toString() != local) {
                        m["localBannerUrl"] = local;
                        rowTouched = true;
                    }
                }
            }
        }
        if (rowTouched) {
            list[i] = m;
            touched = true;
        }
    }
    return touched;
}

double readProcessRssMb() {
    QFile statusFile(QStringLiteral("/proc/self/status"));
    if (!statusFile.open(QIODevice::ReadOnly))
        return 0.0;
    const QByteArray data = statusFile.readAll();
    for (const QByteArray &line : data.split('\n')) {
        if (!line.startsWith("VmRSS:"))
            continue;
        const QByteArray rest = line.mid(6).trimmed();
        qsizetype end = 0;
        while (end < rest.size() && rest.at(end) >= '0' && rest.at(end) <= '9')
            ++end;
        if (end > 0) {
            bool ok = false;
            const qint64 kb = rest.left(end).toLongLong(&ok);
            if (ok && kb > 0)
                return static_cast<double>(kb) / 1024.0;
        }
        break;
    }
    return 0.0;
}

QString normalizeQuality(const QString &resolution) {
    const QString r = resolution.trimmed().toLower();
    if (r == "2160p" || r == "4k" || r == "uhd")
        return QStringLiteral("2160p");
    if (r == "1440p" || r == "2k")
        return QStringLiteral("1440p");
    if (r == "1080p")
        return QStringLiteral("1080p");
    if (r == "720p")
        return QStringLiteral("720p");
    if (r == "480p")
        return QStringLiteral("480p");
    if (r == "360p")
        return QStringLiteral("360p");
    return QStringLiteral("Other");
}

int qualityRank(const QString &normalized) {
    static const QStringList order = {
        QStringLiteral("2160p"), QStringLiteral("1440p"), QStringLiteral("1080p"),
        QStringLiteral("720p"), QStringLiteral("480p"), QStringLiteral("360p"),
        QStringLiteral("Other"),
    };
    const int idx = order.indexOf(normalized);
    return idx >= 0 ? idx : order.size();
}

bool isBetterBucketCandidate(const QVariantMap &cand, const QVariantMap &curr, bool preferPureSub) {
    const bool candSeeded = cand.value("seeders").toInt() > 0;
    const bool currSeeded = curr.value("seeders").toInt() > 0;
    if (candSeeded != currSeeded)
        return candSeeded;

    const bool candBatch = cand.value("isBatch").toBool();
    const bool currBatch = curr.value("isBatch").toBool();
    if (candBatch != currBatch)
        return !candBatch;

    const qreal candConf = cand.value("confidence").toDouble();
    const qreal currConf = curr.value("confidence").toDouble();
    if (qAbs(candConf - currConf) > 1e-6)
        return candConf > currConf;

    const bool candTrusted = cand.value("trusted").toBool();
    const bool currTrusted = curr.value("trusted").toBool();
    if (candTrusted != currTrusted)
        return candTrusted;

    const int candSeeders = cand.value("seeders").toInt();
    const int currSeeders = curr.value("seeders").toInt();
    if (candSeeders != currSeeders)
        return candSeeders > currSeeders;

    if (preferPureSub) {
        const bool candDual = cand.value("dualAudio").toBool();
        const bool currDual = curr.value("dualAudio").toBool();
        if (candDual != currDual)
            return !candDual;
    }
    return false;
}

QStringList toStringList(const QVariant &v) {
    return v.toStringList();
}

Database::Anime animeFromMap(const QVariantMap &m) {
    Database::Anime a;
    a.anilistId = m.value("anilistId", m.value("id")).toInt();
    a.titleRomaji = m.value("titleRomaji").toString();
    a.titleEnglish = m.value("titleEnglish").toString();
    a.nativeTitle = m.value("nativeTitle").toString();
    a.synonyms = toStringList(m.value("synonyms"));
    a.coverUrl = m.value("coverUrl").toString();
    a.coverPath = m.value("coverPath").toString();
    a.bannerUrl = m.value("bannerUrl").toString();
    a.synopsis = truncateSynopsis(m.value("synopsis").toString());
    a.genres = toStringList(m.value("genres"));
    a.seasonYear = m.value("seasonYear").toInt();
    a.episodeCount = m.value("episodes").toInt();
    a.averageScore = m.value("averageScore").toInt();
    a.popularity = m.value("popularity").toInt();
    return a;
}

QVariantMap mapFromAnime(const Database::Anime &a) {
    return QVariantMap{
        {"id", a.anilistId},
        {"anilistId", a.anilistId},
        {"titleRomaji", a.titleRomaji},
        {"titleEnglish", a.titleEnglish},
        {"nativeTitle", a.nativeTitle},
        {"synonyms", a.synonyms},
        {"coverUrl", a.coverUrl},
        {"coverPath", a.coverPath},
        {"bannerUrl", a.bannerUrl},
        {"synopsis", a.synopsis},
        {"genres", a.genres},
        {"episodes", a.episodeCount},
        {"seasonYear", a.seasonYear},
        {"averageScore", a.averageScore},
        {"popularity", a.popularity},
        {"inLibrary", a.inLibrary},
    };
}

} // namespace

Backend::Backend(const QString &dbPath, bool autoFetchHome, QObject *parent)
    : QObject(parent), m_allowPreconnect(autoFetchHome) {
    m_metadata = new MetadataService(this);
    m_source = new SourceAdapter(this);
    m_database = new Database(this);
    m_imageCache = new ImageCache({}, 80LL * 1024 * 1024, this);
    m_torrent = new TorrentEngine(this);
    m_stream = new StreamServer(this);
    m_player = new PlayerEngine(this);

    connect(m_imageCache, &ImageCache::imagesUpdated, this, &Backend::applyCachedImages);

    // Load network backend when available so Wi-Fi only can guard metered links.
    QNetworkInformation::loadDefaultBackend();
    if (auto *netInfo = QNetworkInformation::instance()) {
        connect(netInfo, &QNetworkInformation::isMeteredChanged, this, [this] {
            emit meteredConnectionChanged();
            syncWifiPauseState();
        });
    }

    QString targetPath = dbPath;
    if (targetPath.isEmpty()) {
        const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dataDir);
        targetPath = dataDir + "/kagami.db";
    }
    if (!m_database->open(targetPath))
        setError(tr("Could not open the local database."));

    const QString baseDir = QFileInfo(targetPath).absolutePath();
    m_torrent->configure(baseDir + "/downloads", baseDir + "/resume");
    m_stream->setTorrentCallbacks(
        [this](const QString &hash, qint64 offset, qint64 length) {
            return m_torrent->haveByteRange(hash, offset, length);
        },
        [this](const QString &hash, qint64 offset, qint64 length) {
            m_torrent->prioritise(hash, offset, length);
        });
    m_stream->start();

    loadSettings();
    m_torrent->setSeedAfterComplete(m_seedAfterComplete);
    loadCachedFeeds();
    m_recentSearches = m_database->recentSearches();
    refreshLibrary();
    refreshHistory();

    // Metadata: trending & seasonal feeds.
    auto handleFeed = [this](const char *cacheKey, QVariantList &target, bool includeBanners,
                             auto emitChanged, const QVariantList &results, const QString &error,
                             bool &pendingFlag) {
        pendingFlag = false;
        updateHomeLoadingState();
        if (!error.isEmpty()) {
            setHomeError(error);
            return;
        }
        setHomeError(QString());
        cacheAnimeList(results);
        QJsonArray arr;
        storeCappedFeed(target, &arr, results, kMaxFeedItems,
                        [this](const QVariantMap &raw) { return decorateAnimeMap(raw, false); });
        m_database->saveFeedCache(QLatin1String(cacheKey),
                                  QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
        prewarmArtwork(target, includeBanners, includeBanners ? 5 : 0);
        emitChanged();
    };
    connect(m_metadata, &MetadataService::trendingFetched, this,
            [this, handleFeed](const QVariantList &results, const QString &error) {
                handleFeed("trending", m_trending, true, [this] { emit trendingChanged(); },
                           results, error, m_trendingPending);
            });
    connect(m_metadata, &MetadataService::seasonalFetched, this,
            [this, handleFeed](const QVariantList &results, const QString &error) {
                handleFeed("seasonal", m_seasonal, false, [this] { emit seasonalChanged(); },
                           results, error, m_seasonalPending);
            });

    // Metadata: search results.
    connect(m_metadata, &MetadataService::searchFinished, this,
            [this](const QVariantList &results, const QString &error) {
                setLoading(false);
                if (!error.isEmpty()) {
                    setError(error);
                    return;
                }
                cacheAnimeList(results);
                storeCappedFeed(m_searchResults, nullptr, results, kMaxSearchResults,
                                [this](const QVariantMap &raw) { return decorateAnimeMap(raw, false); });
                prewarmArtwork(m_searchResults);
                emit searchResultsChanged();
            });

    // Metadata: anime details.
    connect(m_metadata, &MetadataService::detailsFetched, this,
            [this](const QVariantMap &details, const QString &error) {
                setDetailsLoading(false);
                if (!error.isEmpty()) {
                    setError(error);
                    return;
                }
                applyDetailsForTest(details);
            });

    // Source adapter: releases found.
    connect(m_source, &SourceAdapter::releasesFound, this,
            [this](const QVariantList &releases, const QString &error) {
                applyReleasesForTest(releases, error);
            });
    connect(m_source, &SourceAdapter::loadingChanged, this, [this] {
        m_releasesLoading = m_source->loading();
        emit releasesLoadingChanged();
    });

    // Torrent updates.
    connect(m_torrent, &TorrentEngine::metadataReady, this,
            [this](const QString &infoHash, const QString &filePath, qint64 fileSize) {
                const QString key = infoHash.toUpper();
                Database::File f = m_database->fileByInfoHash(key);
                if (f.id > 0) {
                    f.path = filePath;
                    if (fileSize > 0)
                        f.bytesTotal = fileSize;
                    if (f.state != "completed")
                        f.state = "downloading";
                    m_database->upsertFile(f);
                }
                refreshDownloads();
                const int animeId = m_currentAnime.value("anilistId").toInt();
                if (animeId > 0)
                    rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
                if (m_preparing && m_preparingInfoHash == key) {
                    const qreal buf = m_torrent->bufferProgress(key);
                    setPreparingState(true, m_preparingTitle,
                                      tr("Preparing stream, %1%…").arg(qRound(buf * 100.0)),
                                      buf, key);
                }
                checkAutoPlay(key);
            });
    connect(m_torrent, &TorrentEngine::pieceAvailable, this, [this](const QString &infoHash) {
        const QString key = infoHash.toUpper();
        m_stream->notifyDataAvailable(key);
        if (m_preparing && m_preparingInfoHash == key) {
            const qreal buf = m_torrent->bufferProgress(key);
            setPreparingState(true, m_preparingTitle,
                              tr("Preparing stream, %1%…").arg(qRound(buf * 100.0)),
                              buf, key);
        }
        checkAutoPlay(key);
    });
    connect(m_torrent, &TorrentEngine::statusChanged, this,
            [this](const TorrentEngine::DownloadStatus &status) {
                const QString key = status.infoHash.toUpper();
                const QString prevState = m_lastSavedStates.value(key);
                const qint64 prevBytes = m_lastSavedBytes.value(key, -1);
                const bool stateChanged = (prevState != status.state);
                const bool significantBytes = (status.bytesDone - prevBytes >= 512 * 1024)
                                              || (status.state == "completed" && prevBytes != status.bytesDone);
                if (stateChanged || significantBytes) {
                    m_database->updateFileState(key, status.state,
                                                status.bytesDone, status.bytesTotal);
                    m_lastSavedStates.insert(key, status.state);
                    m_lastSavedBytes.insert(key, status.bytesDone);
                }
                refreshDownloads();

                if (stateChanged) {
                    const int animeId = m_currentAnime.value("anilistId").toInt();
                    if (animeId > 0)
                        rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
                } else if (significantBytes && !m_currentEpisodes.isEmpty()) {
                    updateEpisodeDownloadProgress(key, status.state, status.bytesDone, status.bytesTotal);
                }

                if (m_autoPlayHashes.contains(key)) {
                    if (status.bufferReady) {
                        checkAutoPlay(key);
                    } else if (status.state == "fetching_metadata") {
                        setPreparingState(true, m_preparingTitle, tr("Finding episode metadata…"), 0.0, key);
                        setStatus(tr("Finding episode metadata…"));
                    } else if (status.state == "downloading") {
                        const qreal buf = status.bufferProgress;
                        const QString msg = tr("Preparing stream, %1%…").arg(qRound(buf * 100.0));
                        setPreparingState(true, m_preparingTitle, msg, buf, key);
                        setStatus(msg);
                    } else if (status.state == "stalled") {
                        const QString msg = tr("No peers yet — still looking, or cancel to pick another release.");
                        setPreparingState(true, m_preparingTitle, msg, status.bufferProgress, key);
                        setStatus(msg);
                    } else if (status.state == "paused") {
                        m_autoPlayHashes.remove(key);
                        if (m_preparingInfoHash == key)
                            clearPreparingState();
                    } else if (status.state == "failed") {
                        m_autoPlayHashes.remove(key);
                        m_stream->cancelTorrentStreams(key);
                        if (m_preparingInfoHash == key)
                            clearPreparingState();
                        setError(!status.error.isEmpty() ? status.error : tr("Download failed."));
                    }
                }
            });
    connect(m_torrent, &TorrentEngine::errorOccurred, this,
            [this](const QString &infoHash, const QString &message) {
                const QString key = infoHash.toUpper();
                m_autoPlayHashes.remove(key);
                m_stream->cancelTorrentStreams(key);
                if (m_preparingInfoHash == key)
                    clearPreparingState();
                setError(message);
            });

    // Player updates.
    connect(m_player, &PlayerEngine::playingChanged, this, [this] {
        m_playerPlaying = m_player->playing();
        emit playerPlayingChanged();
        if (!m_playerPlaying) {
            if (m_playerBuffering) {
                m_playerBuffering = false;
                emit playerBufferingChanged();
            }
            if (m_playingEpisodeId > 0 && m_playerPositionMs > 0)
                saveProgress(m_playingEpisodeId, m_playerPositionMs, m_playerDurationMs, true);
            refreshHistory();
            const int animeId = m_currentAnime.value("anilistId").toInt();
            if (animeId > 0)
                rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
        }
    });
    connect(m_player, &PlayerEngine::pausedChanged, this, [this] {
        m_playerPaused = m_player->paused();
        emit playerPausedChanged();
    });
    connect(m_player, &PlayerEngine::bufferingChanged, this, [this](bool buffering) {
        if (m_playerBuffering == buffering)
            return;
        m_playerBuffering = buffering;
        emit playerBufferingChanged();
    });
    connect(m_player, &PlayerEngine::positionChanged, this, [this](qint64 posMs) {
        m_playerPositionMs = posMs;
        emit playerPositionMsChanged();
        if (m_playingEpisodeId > 0 && posMs > 0)
            saveProgress(m_playingEpisodeId, posMs, m_playerDurationMs);
    });
    connect(m_player, &PlayerEngine::durationChanged, this, [this](qint64 durMs) {
        m_playerDurationMs = durMs;
        emit playerDurationMsChanged();
    });
    connect(m_player, &PlayerEngine::volumeChanged, this, &Backend::playerVolumeChanged);
    connect(m_player, &PlayerEngine::mutedChanged, this, &Backend::playerMutedChanged);
    connect(m_player, &PlayerEngine::tracksChanged, this, &Backend::playerTracksChanged);
    connect(m_player, &PlayerEngine::errorOccurred, this, [this](const QString &msg) {
        setError(msg);
    });
    connect(m_player, &PlayerEngine::playbackFinished, this, [this] {
        if (m_playingEpisodeId > 0) {
            m_database->markWatched(m_playingEpisodeId, true);
            m_lastSavedWatched = true;
            refreshHistory();
            const int animeId = m_currentAnime.value("anilistId").toInt();
            if (animeId > 0)
                rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
        }
        clearError();
        clearStatus();
    });

    // Restore any unfinished torrents from saved resume data.
    if (autoFetchHome)
        m_torrent->loadResumeFiles();
    syncWifiPauseState();
    refreshDownloads();
    for (const auto &v : m_downloads) {
        const QVariantMap m = v.toMap();
        const QString key = m.value("infoHash").toString().toUpper();
        if (!key.isEmpty()) {
            m_lastSavedStates.insert(key, m.value("state").toString());
            m_lastSavedBytes.insert(key, static_cast<qint64>(m.value("bytesDone").toDouble()));
        }
    }

    if (autoFetchHome)
        refreshHome();
}

Backend::~Backend() {
    stopPlayer();
}

bool Backend::torrentAvailable() const {
    return m_torrent->isAvailable();
}

QString Backend::torrentUnavailableReason() const {
    return m_torrent->unavailableReason();
}

void Backend::setLoading(bool loading) {
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void Backend::setDetailsLoading(bool loading) {
    if (m_detailsLoading == loading)
        return;
    m_detailsLoading = loading;
    emit detailsLoadingChanged();
}

void Backend::setHomeLoading(bool loading) {
    if (m_homeLoading == loading)
        return;
    m_homeLoading = loading;
    emit homeLoadingChanged();
}

void Backend::setHomeError(const QString &error) {
    if (m_homeError == error)
        return;
    m_homeError = error;
    emit homeErrorChanged();
}

void Backend::updateHomeLoadingState() {
    const bool next = m_trendingPending || m_seasonalPending;
    const bool finished = m_homeLoading && !next;
    setHomeLoading(next);
    if (finished && m_database)
        m_database->shrinkMemory();
}

void Backend::setStatus(const QString &status) {
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void Backend::setError(const QString &error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void Backend::clearError() {
    setError(QString());
}

void Backend::clearStatus() {
    setStatus(QString());
}

QString Backend::pickDisplayTitle(const QString &romaji, const QString &english) const {
    if (m_titleLanguage == "english" && !english.isEmpty())
        return english;
    return !romaji.isEmpty() ? romaji : english;
}

QString Backend::releaseLabel(const QVariantMap &release) const {
    QStringList parts;
    const QString group = release.value("group").toString().trimmed();
    const QString resolution = release.value("resolution").toString().trimmed();
    if (!group.isEmpty())
        parts << group;
    if (!resolution.isEmpty())
        parts << resolution;
    return parts.join(QStringLiteral(" • "));
}

void Backend::setPreparingState(bool active, const QString &title, const QString &text,
                                qreal progress, const QString &infoHash) {
    const qreal clamped = qBound<qreal>(0.0, progress, 1.0);
    if (m_preparing == active
        && m_preparingTitle == title
        && m_preparingText == text
        && qFuzzyCompare(m_preparingProgress + 1.0, clamped + 1.0)
        && m_preparingInfoHash == infoHash) {
        return;
    }
    m_preparing = active;
    m_preparingTitle = title;
    m_preparingText = text;
    m_preparingProgress = clamped;
    m_preparingInfoHash = infoHash;
    emit preparingChanged();
}

void Backend::clearPreparingState() {
    setPreparingState(false, QString(), QString(), 0.0, QString());
}

void Backend::setWifiOnly(bool wifiOnly) {
    if (m_wifiOnly == wifiOnly)
        return;
    m_wifiOnly = wifiOnly;
    if (!wifiOnly)
        m_meteredBypassActive = false;
    m_database->setSetting("wifi_only", wifiOnly ? "1" : "0");
    syncWifiPauseState();
    emit settingsChanged();
    emit meteredConnectionChanged();
}

QVariantMap Backend::decorateAnimeMap(const QVariantMap &raw, bool prefetchImages) const {
    QVariantMap out = raw;
    const int id = raw.value("anilistId", raw.value("id")).toInt();
    out["id"] = id;
    out["anilistId"] = id;
    const QString romaji = raw.value("titleRomaji").toString();
    const QString english = raw.value("titleEnglish").toString();
    out["displayTitle"] = pickDisplayTitle(romaji, english);
    out["altTitle"] = (m_titleLanguage == "english") ? (romaji != english ? romaji : QString())
                                                     : (english != romaji ? english : QString());
    out["inLibrary"] = isInLibrary(id);

    const QString remoteCover = raw.value("remoteCoverUrl", raw.value("coverUrl")).toString();
    const QString remoteBanner = raw.value("remoteBannerUrl", raw.value("bannerUrl")).toString();
    if (out.contains("synopsis"))
        out["synopsis"] = truncateSynopsis(out.value("synopsis").toString());
    out["remoteCoverUrl"] = remoteCover;
    out["remoteBannerUrl"] = remoteBanner;
    out["coverUrl"] = remoteCover;
    out["bannerUrl"] = remoteBanner;
    out["localCoverUrl"] = resolveImageUrl(m_imageCache, remoteCover, prefetchImages);
    out["localBannerUrl"] = resolveImageUrl(m_imageCache, remoteBanner, prefetchImages);
    return out;
}

void Backend::prewarmArtwork(const QVariantList &items, bool includeBanners, int bannerLimit) {
    if (!m_imageCache)
        return;
    QStringList urls;
    for (int i = 0; i < items.size(); ++i) {
        const QVariantMap m = items[i].toMap();
        const QString cover = m.value("remoteCoverUrl", m.value("coverUrl")).toString();
        if (!cover.isEmpty())
            urls << cover;
        if (includeBanners && (bannerLimit <= 0 || i < bannerLimit)) {
            const QString banner = m.value("remoteBannerUrl", m.value("bannerUrl")).toString();
            if (!banner.isEmpty())
                urls << banner;
        }
    }
    m_imageCache->prefetch(urls);
}

void Backend::applyCachedImages(const QSet<QString> &remoteUrls) {
    if (remoteUrls.isEmpty() || !m_imageCache)
        return;

    if (updateListImageUrls(m_trending, remoteUrls, true, m_imageCache, false))
        emit trendingChanged();
    if (updateListImageUrls(m_seasonal, remoteUrls, false, m_imageCache, false))
        emit seasonalChanged();
    if (updateListImageUrls(m_searchResults, remoteUrls, false, m_imageCache, false))
        emit searchResultsChanged();
    if (updateListImageUrls(m_library, remoteUrls, false, m_imageCache, false))
        emit libraryChanged();
    if (updateListImageUrls(m_continueWatching, remoteUrls, false, m_imageCache, false))
        emit continueWatchingChanged();
    if (updateListImageUrls(m_watchHistory, remoteUrls, false, m_imageCache, false))
        emit watchHistoryChanged();

    if (updateListImageUrls(m_downloads, remoteUrls, false, m_imageCache, false)) {
        for (auto it = m_downloadMetaCache.begin(); it != m_downloadMetaCache.end(); ++it) {
            if (!it->remoteCoverUrl.isEmpty() && remoteUrls.contains(it->remoteCoverUrl))
                it->coverUrl = resolveImageUrl(m_imageCache, it->remoteCoverUrl, false);
        }
        emit downloadsChanged();
    }

    if (!m_currentAnime.isEmpty()) {
        QVariantList single{m_currentAnime};
        if (updateListImageUrls(single, remoteUrls, true, m_imageCache, false)) {
            m_currentAnime = single.first().toMap();
            emit currentAnimeChanged();
        }
    }
}

void Backend::clearLocalImageUrls() {
    static const QSet<QString> kEmpty;
    if (updateListImageUrls(m_trending, kEmpty, true, nullptr, true))
        emit trendingChanged();
    if (updateListImageUrls(m_seasonal, kEmpty, false, nullptr, true))
        emit seasonalChanged();
    if (updateListImageUrls(m_searchResults, kEmpty, false, nullptr, true))
        emit searchResultsChanged();
    if (updateListImageUrls(m_library, kEmpty, false, nullptr, true))
        emit libraryChanged();
    if (updateListImageUrls(m_continueWatching, kEmpty, false, nullptr, true))
        emit continueWatchingChanged();
    if (updateListImageUrls(m_watchHistory, kEmpty, false, nullptr, true))
        emit watchHistoryChanged();
    if (updateListImageUrls(m_downloads, kEmpty, false, nullptr, true))
        emit downloadsChanged();
    for (auto it = m_downloadMetaCache.begin(); it != m_downloadMetaCache.end(); ++it)
        it->coverUrl.clear();
    if (!m_currentAnime.isEmpty()) {
        QVariantList single{m_currentAnime};
        if (updateListImageUrls(single, kEmpty, true, nullptr, true)) {
            m_currentAnime = single.first().toMap();
            emit currentAnimeChanged();
        }
    }
}

void Backend::invalidateDownloadMeta() {
    m_downloadMetaCache.clear();
}

void Backend::cacheAnimeList(const QVariantList &items) {
    for (const auto &v : items)
        cacheAnimeMap(v.toMap());
}

void Backend::cacheAnimeMap(const QVariantMap &m) {
    Database::Anime a = animeFromMap(m);
    if (a.anilistId > 0)
        m_database->upsertAnime(a, true);
}

void Backend::loadCachedFeeds() {
    auto loadList = [this](const QString &key) -> QVariantList {
        QVariantList out;
        const QString json = m_database->loadFeedCache(key);
        if (json.isEmpty())
            return out;
        const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
        if (!doc.isArray())
            return out;
        for (const auto &v : doc.array()) {
            if (out.size() >= kMaxFeedItems)
                break;
            if (v.isObject())
                out << decorateAnimeMap(v.toObject().toVariantMap(), false);
        }
        return out;
    };
    const QVariantList loadedTrending = loadList("trending");
    const QVariantList loadedSeasonal = loadList("seasonal");
    if (!loadedTrending.isEmpty()) {
        m_trending = loadedTrending;
        prewarmArtwork(m_trending, true, 5);
        emit trendingChanged();
    }
    if (!loadedSeasonal.isEmpty()) {
        m_seasonal = loadedSeasonal;
        prewarmArtwork(m_seasonal);
        emit seasonalChanged();
    }
}

void Backend::loadSettings() {
    m_preferredQuality = m_database->setting("preferred_quality", "1080p");
    m_wifiOnly = m_database->setting("wifi_only", "1") != "0";
    m_seedAfterComplete = m_database->setting("seed_after_complete", "0") == "1";
    m_subtitleLanguage = m_database->setting("subtitle_language", "en");
    m_titleLanguage = m_database->setting("title_language", "romaji");
    m_uiTheme = normalizeUiTheme(m_database->setting("ui_theme", "omarchy"));
    if (const QString envTheme = qEnvironmentVariable("OMARCHY_LOOK_THEME"); !envTheme.isEmpty())
        m_uiTheme = normalizeUiTheme(envTheme);
    m_glassEffects = m_database->setting("glass_effects", "1") != "0";
    bool opacityOk = false;
    const double loadedOpacity = m_database->setting("glass_opacity", "0.42").toDouble(&opacityOk);
    m_glassOpacity = (opacityOk && std::isfinite(loadedOpacity)) ? std::clamp(loadedOpacity, 0.10, 0.95) : 0.42;
}

void Backend::setUiTheme(const QString &themeId) {
    const QString normalized = normalizeUiTheme(themeId);
    if (m_uiTheme == normalized)
        return;
    m_uiTheme = normalized;
    m_database->setSetting("ui_theme", normalized);
    emit uiThemeChanged();
}

void Backend::setGlassEffects(bool enabled) {
    if (m_glassEffects == enabled)
        return;
    m_glassEffects = enabled;
    m_database->setSetting("glass_effects", enabled ? "1" : "0");
    emit glassEffectsChanged();
}

void Backend::setGlassOpacity(double value) {
    const double clamped = std::isfinite(value) ? std::clamp(value, 0.10, 0.95) : 0.42;
    if (qAbs(m_glassOpacity - clamped) < 0.001)
        return;
    m_glassOpacity = clamped;
    m_database->setSetting("glass_opacity", QString::number(clamped, 'f', 3));
    emit glassOpacityChanged();
}

void Backend::clearImageCache() {
    if (m_imageCache)
        m_imageCache->clear();
    clearLocalImageUrls();
    QPixmapCache::clear();
    if (m_database)
        m_database->shrinkMemory();
    const qint64 nextBytes = m_imageCache ? m_imageCache->cacheBytes() : 0;
    if (m_imageCacheBytes != nextBytes) {
        m_imageCacheBytes = nextBytes;
        emit imageCacheBytesChanged();
    }
    refreshDiagnostics();
}

void Backend::refreshDiagnostics() {
    const qint64 nextBytes = m_imageCache ? m_imageCache->cacheBytes() : 0;
    if (m_imageCacheBytes != nextBytes) {
        m_imageCacheBytes = nextBytes;
        emit imageCacheBytesChanged();
    }
    const double nextRss = readProcessRssMb();
    if (qAbs(m_memoryUsageMb - nextRss) >= 0.05) {
        m_memoryUsageMb = nextRss;
        emit memoryUsageMbChanged();
    }
}

void Backend::setPreferredQuality(const QString &quality) {
    if (m_preferredQuality == quality)
        return;
    m_preferredQuality = quality;
    m_database->setSetting("preferred_quality", quality);
    if (!m_releases.isEmpty()) {
        rebuildQualityBuckets();
        emit releasesChanged();
    }
    emit settingsChanged();
}

void Backend::setSeedAfterComplete(bool seed) {
    if (m_seedAfterComplete == seed)
        return;
    m_seedAfterComplete = seed;
    m_database->setSetting("seed_after_complete", seed ? "1" : "0");
    m_torrent->setSeedAfterComplete(seed);
    emit settingsChanged();
}

void Backend::setSubtitleLanguage(const QString &lang) {
    if (m_subtitleLanguage == lang)
        return;
    m_subtitleLanguage = lang;
    m_database->setSetting("subtitle_language", lang);
    emit settingsChanged();
}

void Backend::setTitleLanguage(const QString &lang) {
    const QString normalized = (lang == "english") ? "english" : "romaji";
    if (m_titleLanguage == normalized)
        return;
    m_titleLanguage = normalized;
    m_database->setSetting("title_language", normalized);
    emit settingsChanged();
    relabelAllTitles();
}

void Backend::relabelAllTitles() {
    for (int i = 0; i < m_trending.size(); ++i)
        m_trending[i] = decorateAnimeMap(m_trending[i].toMap(), false);
    emit trendingChanged();

    for (int i = 0; i < m_seasonal.size(); ++i)
        m_seasonal[i] = decorateAnimeMap(m_seasonal[i].toMap(), false);
    emit seasonalChanged();

    for (int i = 0; i < m_searchResults.size(); ++i)
        m_searchResults[i] = decorateAnimeMap(m_searchResults[i].toMap(), false);
    emit searchResultsChanged();

    if (!m_currentAnime.isEmpty()) {
        m_currentAnime = decorateAnimeMap(m_currentAnime, false);
        emit currentAnimeChanged();
    }
    invalidateDownloadMeta();
    refreshLibrary();
    refreshDownloads();
    refreshHistory();
}

void Backend::setQuery(const QString &query) {
    if (m_query == query)
        return;
    m_query = query;
    emit queryChanged();
}

void Backend::setSelectedEpisodeIndex(int index) {
    if (m_selectedEpisodeIndex == index)
        return;
    m_selectedEpisodeIndex = index;
    m_selectedEpisode = (index >= 0 && index < m_currentEpisodes.size())
                            ? m_currentEpisodes[index].toMap()
                            : QVariantMap();
    emit selectedEpisodeChanged();
}

void Backend::refreshHome() {
    setHomeError(QString());
    m_trendingPending = true;
    m_seasonalPending = true;
    updateHomeLoadingState();
    m_metadata->fetchTrending(12);
    m_metadata->fetchSeasonal(18);
}

void Backend::resetHomeError() {
    setHomeError(QString());
}

void Backend::setActiveFilter(const QString &filter) {
    if (m_activeFilter == filter)
        return;
    m_activeFilter = filter;
    emit activeFilterChanged();
}

void Backend::search() {
    const QString trimmed = m_query.trimmed();
    if (trimmed.isEmpty()) {
        setError(tr("Enter an anime title to search for."));
        return;
    }
    setActiveFilter(QString());
    m_database->addSearchQuery(trimmed);
    m_recentSearches = m_database->recentSearches();
    emit recentSearchesChanged();

    setLoading(true);
    setError(QString());
    m_searchResults.clear();
    emit searchResultsChanged();
    m_metadata->search(trimmed);
}

void Backend::browseGenre(const QString &genre) {
    const QString trimmed = genre.trimmed();
    if (trimmed.isEmpty())
        return;

    setQuery(QString());
    setActiveFilter(trimmed);
    setLoading(true);
    setError(QString());
    m_searchResults.clear();
    emit searchResultsChanged();

    if (trimmed.compare(QLatin1String("Isekai"), Qt::CaseInsensitive) == 0)
        m_metadata->searchByTag(QStringLiteral("Isekai"));
    else if (trimmed.compare(QLatin1String("Newly Released"), Qt::CaseInsensitive) == 0)
        m_metadata->fetchNewlyReleased();
    else
        m_metadata->searchByGenre(trimmed);
}

void Backend::clearBrowseFilter() {
    m_metadata->cancelSearch();
    setActiveFilter(QString());
    setLoading(false);
    setError(QString());
    m_searchResults.clear();
    emit searchResultsChanged();
}

void Backend::runSearchQuery(const QString &query) {
    setQuery(query);
    search();
}

void Backend::clearSearchHistory() {
    m_database->clearSearchHistory();
    m_recentSearches.clear();
    m_database->shrinkMemory();
    emit recentSearchesChanged();
}

void Backend::selectAnime(int anilistId) {
    if (anilistId <= 0)
        return;
    clearError();
    if (!m_preparing)
        clearStatus();
    closeReleaseSheet();
    m_selectedEpisodeIndex = -1;
    m_selectedEpisode.clear();
    emit selectedEpisodeChanged();

    const Database::Anime cached = m_database->animeByAnilistId(anilistId);
    if (cached.anilistId > 0) {
        m_currentAnime = decorateAnimeMap(mapFromAnime(cached));
        m_currentAnimeInLibrary = cached.inLibrary;
        emit currentAnimeChanged();
        emit currentAnimeInLibraryChanged();
        rebuildCurrentEpisodes(anilistId, cached.episodeCount);
    } else {
        m_currentAnime.clear();
        m_currentEpisodes.clear();
        m_currentAnimeInLibrary = false;
        emit currentAnimeChanged();
        emit currentEpisodesChanged();
        emit currentAnimeInLibraryChanged();
    }

    setDetailsLoading(true);
    m_metadata->details(anilistId);
    if (m_allowPreconnect)
        m_source->preconnect();
}

bool Backend::meteredConnection() const {
    if (auto *info = QNetworkInformation::instance())
        return info->isMetered();
    return false;
}

bool Backend::isMeteredBlocked() const {
    if (!m_wifiOnly || m_meteredBypassActive)
        return false;
    return meteredConnection();
}

void Backend::syncWifiPauseState() {
    m_torrent->setWifiPaused(isMeteredBlocked());
}

void Backend::allowMeteredOnce() {
    if (m_meteredBypassActive)
        return;
    m_meteredBypassActive = true;
    emit meteredConnectionChanged();
    syncWifiPauseState();
    if (m_error == tr("Paused: current connection is metered (Wi-Fi only is enabled in Settings)."))
        clearError();
    setStatus(tr("Metered connection allowed for this session."));
}

void Backend::rebuildCurrentEpisodes(int anilistId, int episodeCount) {
    const int nextAiring = m_currentAnime.value("nextAiringEpisode").toInt();
    if (nextAiring > 1)
        episodeCount = qMax(episodeCount, nextAiring - 1);
    if (episodeCount > 0)
        m_database->ensureEpisodes(anilistId, episodeCount, tr("Episode %1"));

    const QVector<Database::Episode> stored = m_database->episodesForAnime(anilistId);
    const QHash<int, Database::Progress> progressMap = m_database->progressForAnime(anilistId);
    const QHash<int, QVector<Database::File>> filesMap = m_database->filesForAnime(anilistId);

    QVariantList next;
    next.reserve(stored.size());
    for (const auto &ep : stored) {
        const Database::Progress prog = progressMap.value(ep.id);
        const QVector<Database::File> files = filesMap.value(ep.id);
        QString filePath;
        QString fileState;
        QString infoHash;
        bool downloaded = false;
        bool downloading = false;
        qreal downloadProgress = 0.0;
        for (const auto &f : files) {
            const TorrentEngine::DownloadStatus live = m_torrent->status(f.infoHash);
            const QString state = live.infoHash.isEmpty() ? f.state : live.state;
            const QString path = !live.filePath.isEmpty() ? live.filePath : f.path;
            const qint64 total = live.bytesTotal > 0 ? live.bytesTotal : f.bytesTotal;
            const qint64 done = live.bytesDone > 0 ? live.bytesDone : f.bytesDone;
            if (state == "completed" && !path.isEmpty() && QFileInfo::exists(path)) {
                filePath = path;
                fileState = state;
                infoHash = f.infoHash;
                downloaded = true;
                downloadProgress = 1.0;
                break;
            }
            if (infoHash.isEmpty()) {
                infoHash = f.infoHash;
                fileState = state;
                filePath = path;
                downloading = (state == "downloading" || state == "fetching_metadata"
                               || state == "queued" || state == "paused" || state == "stalled");
                downloadProgress = total > 0 ? qBound<qreal>(0.0, qreal(done) / total, 1.0) : 0.0;
            }
        }
        const qreal ratio = (prog.durationMs > 0)
                                ? qBound<qreal>(0.0, qreal(prog.positionMs) / prog.durationMs, 1.0)
                                : 0.0;
        next << QVariantMap{
            {"id", ep.id},
            {"animeId", ep.animeId},
            {"number", ep.number},
            {"title", ep.title},
            {"watched", prog.watched},
            {"positionMs", static_cast<qreal>(prog.positionMs)},
            {"durationMs", static_cast<qreal>(prog.durationMs)},
            {"progress", prog.watched ? 1.0 : ratio},
            {"downloaded", downloaded},
            {"downloading", downloading},
            {"downloadProgress", downloadProgress},
            {"filePath", filePath},
            {"fileState", fileState},
            {"infoHash", infoHash},
        };
    }
    const QString nextRange = next.isEmpty()
                                  ? QString()
                                  : QStringLiteral("%1–%2")
                                        .arg(next.first().toMap().value("number").toInt())
                                        .arg(next.last().toMap().value("number").toInt());
    if (next == m_currentEpisodes && nextRange == m_episodeRange)
        return;
    m_currentEpisodes = std::move(next);
    m_episodeRange = nextRange;
    emit currentEpisodesChanged();

    if (m_selectedEpisodeIndex >= 0 && m_selectedEpisodeIndex < m_currentEpisodes.size()) {
        m_selectedEpisode = m_currentEpisodes[m_selectedEpisodeIndex].toMap();
        emit selectedEpisodeChanged();
    }
}

void Backend::updateEpisodeDownloadProgress(const QString &infoHash, const QString &state,
                                            qint64 bytesDone, qint64 bytesTotal) {
    bool changed = false;
    const qreal progress = bytesTotal > 0 ? qBound<qreal>(0.0, qreal(bytesDone) / bytesTotal, 1.0) : 0.0;
    for (int i = 0; i < m_currentEpisodes.size(); ++i) {
        QVariantMap ep = m_currentEpisodes[i].toMap();
        if (ep.value("infoHash").toString().compare(infoHash, Qt::CaseInsensitive) != 0)
            continue;
        ep["fileState"] = state;
        ep["downloadProgress"] = (state == "completed") ? 1.0 : progress;
        ep["downloading"] = (state == "downloading" || state == "fetching_metadata"
                             || state == "queued" || state == "paused" || state == "stalled");
        m_currentEpisodes[i] = ep;
        if (i == m_selectedEpisodeIndex) {
            m_selectedEpisode = ep;
            emit selectedEpisodeChanged();
        }
        changed = true;
    }
    if (changed)
        emit currentEpisodesChanged();
}

void Backend::openEpisodeReleases(int index) {
    if (index < 0 || index >= m_currentEpisodes.size()) {
        setError(tr("Select an episode first."));
        return;
    }
    m_autoStreamBest = false;
    m_autoStreamEpisodeIndex = -1;
    clearError();
    setSelectedEpisodeIndex(index);
    const QVariantMap ep = m_currentEpisodes[index].toMap();

    m_releases.clear();
    m_subQualities.clear();
    m_dubQualities.clear();
    m_releasesError.clear();
    m_releasesLoading = true;
    m_releaseSheetOpen = true;
    emit releasesChanged();
    emit releasesErrorChanged();
    emit releasesLoadingChanged();
    emit releaseSheetOpenChanged();

    const QStringList titles = m_metadata->searchTitlesFor(m_currentAnime);
    m_source->search(titles, ep.value("number").toInt(), m_preferredQuality);
}

void Backend::searchReleasesManual(const QString &query) {
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        m_releasesError = tr("Enter a search query for Nyaa.");
        emit releasesErrorChanged();
        return;
    }
    m_autoStreamBest = false;
    m_autoStreamEpisodeIndex = -1;
    clearError();
    m_releases.clear();
    m_subQualities.clear();
    m_dubQualities.clear();
    m_releasesError.clear();
    m_releasesLoading = true;
    if (!m_releaseSheetOpen) {
        m_releaseSheetOpen = true;
        emit releaseSheetOpenChanged();
    }
    emit releasesChanged();
    emit releasesErrorChanged();
    emit releasesLoadingChanged();

    const int episodeNumber = m_selectedEpisode.value("number").toInt();
    m_source->searchManual(trimmed, episodeNumber, m_preferredQuality);
}

void Backend::retryEpisodeReleases() {
    if (m_selectedEpisodeIndex >= 0)
        openEpisodeReleases(m_selectedEpisodeIndex);
}

void Backend::closeReleaseSheet() {
    if (m_releasesLoading && !m_autoStreamBest) {
        m_source->cancel();
        m_releasesLoading = false;
        emit releasesLoadingChanged();
    }
    const bool hadReleases = !m_releases.isEmpty() || !m_subQualities.isEmpty() || !m_dubQualities.isEmpty();
    m_releases.clear();
    m_subQualities.clear();
    m_dubQualities.clear();
    m_releases.squeeze();
    m_subQualities.squeeze();
    m_dubQualities.squeeze();
    if (hadReleases)
        emit releasesChanged();
    if (!m_releaseSheetOpen)
        return;
    m_releaseSheetOpen = false;
    emit releaseSheetOpenChanged();
}

void Backend::streamBestRelease(int index) {
    const int targetIndex = (index >= 0) ? index : m_selectedEpisodeIndex;
    if (targetIndex < 0 || targetIndex >= m_currentEpisodes.size()) {
        setError(tr("Select an episode first."));
        return;
    }
    setSelectedEpisodeIndex(targetIndex);
    const QVariantMap ep = m_currentEpisodes[targetIndex].toMap();
    if (ep.value("downloaded").toBool() && QFileInfo::exists(ep.value("filePath").toString())) {
        playLocalFile(ep.value("id").toInt(), ep.value("filePath").toString());
        return;
    }
    const QString existingHash = ep.value("infoHash").toString().toUpper();
    if (ep.value("downloading").toBool() && !existingHash.isEmpty()) {
        streamDownload(existingHash);
        return;
    }
    if (!m_torrent->isAvailable()) {
        setError(m_torrent->unavailableReason());
        return;
    }
    if (isMeteredBlocked()) {
        setError(tr("Paused: current connection is metered (Wi-Fi only is enabled in Settings)."));
        return;
    }

    clearError();
    const QString animeTitle = m_currentAnime.value("displayTitle").toString();
    const QString title = animeTitle.isEmpty()
                              ? ep.value("title").toString()
                              : QString("%1 — %2").arg(animeTitle, ep.value("title").toString());
    m_autoStreamBest = true;
    m_autoStreamEpisodeIndex = targetIndex;
    setPreparingState(true, title, tr("Finding best release…"), 0.0, QString());
    setStatus(tr("Finding best release…"));

    const QStringList titles = m_metadata->searchTitlesFor(m_currentAnime);
    m_source->search(titles, ep.value("number").toInt(), m_preferredQuality);
}

void Backend::cancelPreparing() {
    if (m_autoStreamBest) {
        m_source->cancel();
        m_autoStreamBest = false;
        m_autoStreamEpisodeIndex = -1;
        if (m_releasesLoading) {
            m_releasesLoading = false;
            emit releasesLoadingChanged();
        }
    }
    const QString hash = m_preparingInfoHash;
    if (!hash.isEmpty()) {
        m_autoPlayHashes.remove(hash);
        m_stream->cancelTorrentStreams(hash);
        if (m_streamOwnedHashes.remove(hash))
            m_torrent->pause(hash);
    }
    clearPreparingState();
    setStatus(tr("Stream cancelled."));
}

void Backend::streamEpisode() {
    if (m_selectedEpisodeIndex < 0 || m_selectedEpisodeIndex >= m_currentEpisodes.size()) {
        setError(tr("Select an episode first."));
        return;
    }
    const QVariantMap ep = m_currentEpisodes[m_selectedEpisodeIndex].toMap();
    if (ep.value("downloaded").toBool()) {
        playLocalFile(ep.value("id").toInt(), ep.value("filePath").toString());
        return;
    }
    if (ep.value("downloading").toBool() && !ep.value("infoHash").toString().isEmpty()) {
        streamDownload(ep.value("infoHash").toString());
        return;
    }
    openEpisodeReleases(m_selectedEpisodeIndex);
}

void Backend::beginTorrentForRelease(const QVariantMap &release, bool autoPlay) {
    if (!m_torrent->isAvailable()) {
        if (autoPlay)
            clearPreparingState();
        setError(m_torrent->unavailableReason());
        return;
    }
    const QString magnet = release.value("magnetLink").toString();
    const QString infoHash = TorrentEngine::extractInfoHash(magnet);
    if (magnet.isEmpty() || infoHash.isEmpty()) {
        if (autoPlay)
            clearPreparingState();
        setError(tr("Invalid magnet link."));
        return;
    }

    const TorrentEngine::DownloadStatus existingLive = m_torrent->status(infoHash);
    const Database::File existingDb = m_database->fileByInfoHash(infoHash);
    const QString existingPath = !existingLive.filePath.isEmpty() ? existingLive.filePath : existingDb.path;
    if (autoPlay
        && (existingLive.state == "completed" || existingDb.state == "completed")
        && !existingPath.isEmpty() && QFileInfo::exists(existingPath)) {
        closeReleaseSheet();
        clearError();
        playLocalFile(existingDb.episodeId > 0 ? existingDb.episodeId : m_selectedEpisode.value("id").toInt(),
                      existingPath);
        return;
    }

    if (isMeteredBlocked()) {
        if (autoPlay)
            clearPreparingState();
        setError(tr("Paused: current connection is metered (Wi-Fi only is enabled in Settings)."));
        return;
    }

    const int episodeId = m_selectedEpisode.value("id").toInt();
    const int episodeNumber = m_selectedEpisode.value("number").toInt();
    const QString animeTitle = m_currentAnime.value("displayTitle").toString();
    const QString epTitle = m_selectedEpisode.value("title").toString();
    const QString displayName = !release.value("title").toString().isEmpty()
                                    ? release.value("title").toString()
                                    : (animeTitle.isEmpty() ? QString() : QString("%1 — %2").arg(animeTitle, epTitle));
    const QString prepTitle = (!animeTitle.isEmpty() && !epTitle.isEmpty())
                                  ? QString("%1 — %2").arg(animeTitle, epTitle)
                                  : displayName;
    const QString label = releaseLabel(release);
    if (!label.isEmpty())
        m_hashReleaseLabels.insert(infoHash, label);

    if (episodeId > 0) {
        Database::File f = existingDb;
        f.episodeId = episodeId;
        f.infoHash = infoHash;
        const qint64 relSize = static_cast<qint64>(release.value("size").toDouble());
        if (f.bytesTotal <= 0 && relSize > 0)
            f.bytesTotal = relSize;
        if (f.state.isEmpty() || f.state == "failed")
            f.state = "fetching_metadata";
        m_database->upsertFile(f);
    }

    closeReleaseSheet();
    clearError();

    if (autoPlay) {
        m_autoStreamBest = false;
        m_autoStreamEpisodeIndex = -1;
        m_autoPlayHashes.clear();
        m_autoPlayHashes.insert(infoHash);
        if (existingLive.infoHash.isEmpty())
            m_streamOwnedHashes.insert(infoHash);
        const qreal buf = m_torrent->bufferProgress(infoHash);
        const QString msg = existingLive.hasMetadata
                                ? tr("Preparing stream, %1%…").arg(qRound(buf * 100.0))
                                : tr("Finding episode metadata…");
        setPreparingState(true, prepTitle, msg, buf, infoHash);
        setStatus(msg);
        m_torrent->add(magnet, episodeNumber, displayName);
        m_torrent->reprioritiseForStream(infoHash);
        if (m_torrent->status(infoHash).state == "paused")
            m_torrent->resume(infoHash);
        if (m_torrent->isInitialBufferReady(infoHash)) {
            m_autoPlayHashes.remove(infoHash);
            startStreamingTorrent(infoHash);
            return;
        }
    } else {
        m_autoPlayHashes.remove(infoHash);
        m_streamOwnedHashes.remove(infoHash);
        setStatus(tr("Download started."));
        m_torrent->add(magnet, episodeNumber, displayName);
        if (m_torrent->status(infoHash).state == "paused")
            m_torrent->resume(infoHash);
    }

    refreshDownloads();
    const int animeId = m_currentAnime.value("anilistId").toInt();
    if (animeId > 0)
        rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
}

void Backend::downloadRelease(const QVariantMap &release) {
    beginTorrentForRelease(release, false);
}

void Backend::streamRelease(const QVariantMap &release) {
    beginTorrentForRelease(release, true);
}

void Backend::startStreamingTorrent(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    const TorrentEngine::DownloadStatus st = m_torrent->status(key);
    const Database::File f = m_database->fileByInfoHash(key);
    const QString filePath = !st.filePath.isEmpty() ? st.filePath : f.path;
    const qint64 fileSize = st.bytesTotal > 0 ? st.bytesTotal : f.bytesTotal;
    const int episodeId = f.episodeId;

    if (filePath.isEmpty()) {
        clearPreparingState();
        setError(tr("Torrent metadata is not ready yet."));
        return;
    }

    if (st.state == "completed" && QFileInfo::exists(filePath)) {
        playLocalFile(episodeId, filePath);
        return;
    }

    const QString url = m_stream->registerTorrentFile(
        "tor_" + key, filePath, key, fileSize);
    if (url.isEmpty()) {
        clearPreparingState();
        setError(tr("Could not start the local stream server."));
        return;
    }

    qint64 resumePos = 0;
    if (episodeId > 0) {
        const Database::Progress p = m_database->progressForEpisode(episodeId);
        resumePos = p.watched ? 0 : p.positionMs;
        m_lastSavedWatched = p.watched;
    } else {
        m_lastSavedWatched = false;
    }

    m_playingEpisodeId = episodeId;
    m_lastSavedPositionMs = -1;
    m_lastSavedDurationMs = -1;
    const Database::Episode ep = episodeId > 0 ? m_database->episodeById(episodeId) : Database::Episode{};
    const Database::Anime anime = ep.animeId > 0 ? m_database->animeByAnilistId(ep.animeId) : Database::Anime{};
    const QString animeTitle = pickDisplayTitle(anime.titleRomaji, anime.titleEnglish);
    m_playerTitle = animeTitle.isEmpty()
                        ? (!st.name.isEmpty() ? st.name : QFileInfo(filePath).fileName())
                        : QString("%1 — %2").arg(animeTitle, ep.title);
    const QString label = m_hashReleaseLabels.value(key);
    m_playerSubtitle = label.isEmpty() ? tr("Streaming") : QString("%1 • %2").arg(tr("Streaming"), label);
    m_playerCoverUrl = m_imageCache ? m_imageCache->cachedUrl(anime.coverUrl) : QString();
    emit playerTitleChanged();

    clearPreparingState();
    const QString slang = (m_subtitleLanguage == "none") ? QString() : m_subtitleLanguage;
    m_player->play(url, resumePos, m_playerTitle, slang);
    setStatus(tr("Streaming %1.").arg(m_playerTitle));
}

void Backend::checkAutoPlay(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    if (!m_autoPlayHashes.contains(key))
        return;
    if (!m_torrent->isInitialBufferReady(key))
        return;
    m_autoPlayHashes.remove(key);
    startStreamingTorrent(key);
}

void Backend::streamDownload(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    const TorrentEngine::DownloadStatus st = m_torrent->status(key);
    const Database::File f = m_database->fileByInfoHash(key);
    const QString path = !st.filePath.isEmpty() ? st.filePath : f.path;
    if ((st.state == "completed" || f.state == "completed") && !path.isEmpty() && QFileInfo::exists(path)) {
        playLocalFile(f.episodeId, path);
        return;
    }
    if (!m_torrent->isAvailable()) {
        setError(m_torrent->unavailableReason());
        return;
    }
    if (isMeteredBlocked()) {
        setError(tr("Paused: current connection is metered (Wi-Fi only is enabled in Settings)."));
        return;
    }
    m_torrent->reprioritiseForStream(key);
    if (st.state == "paused")
        m_torrent->resume(key);
    if (m_torrent->isInitialBufferReady(key)) {
        startStreamingTorrent(key);
        return;
    }

    const Database::Episode ep = f.episodeId > 0 ? m_database->episodeById(f.episodeId) : Database::Episode{};
    const Database::Anime anime = ep.animeId > 0 ? m_database->animeByAnilistId(ep.animeId) : Database::Anime{};
    const QString animeTitle = pickDisplayTitle(anime.titleRomaji, anime.titleEnglish);
    const QString prepTitle = (!animeTitle.isEmpty() && !ep.title.isEmpty())
                                  ? QString("%1 — %2").arg(animeTitle, ep.title)
                                  : (!st.name.isEmpty() ? st.name : QFileInfo(path).completeBaseName());

    m_autoStreamBest = false;
    m_autoStreamEpisodeIndex = -1;
    m_autoPlayHashes.clear();
    m_autoPlayHashes.insert(key);
    const qreal buf = m_torrent->bufferProgress(key);
    const QString msg = st.hasMetadata
                            ? tr("Preparing stream, %1%…").arg(qRound(buf * 100.0))
                            : tr("Finding episode metadata…");
    setPreparingState(true, prepTitle, msg, buf, key);
    setStatus(msg);
}

void Backend::copyMagnet(const QString &magnetLink) {
    if (magnetLink.isEmpty())
        return;
    if (auto *cb = QGuiApplication::clipboard())
        cb->setText(magnetLink);
    setStatus(tr("Magnet link copied."));
}

void Backend::openMagnet(const QString &magnetLink) {
    if (magnetLink.isEmpty())
        return;
    if (!QDesktopServices::openUrl(QUrl(magnetLink)))
        setError(tr("No external BitTorrent client is registered for magnet links."));
    else
        setStatus(tr("Opened magnet link in your BitTorrent client."));
}

void Backend::pauseDownload(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    m_autoPlayHashes.remove(key);
    if (m_preparingInfoHash == key)
        clearPreparingState();
    m_stream->cancelTorrentStreams(key);
    m_torrent->pause(key);
}

void Backend::resumeDownload(const QString &infoHash) {
    if (isMeteredBlocked()) {
        setError(tr("Paused: current connection is metered (Wi-Fi only is enabled in Settings)."));
        return;
    }
    m_torrent->resume(infoHash);
}

void Backend::cancelDownload(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    m_autoPlayHashes.remove(key);
    m_streamOwnedHashes.remove(key);
    m_hashReleaseLabels.remove(key);
    invalidateDownloadMeta();
    if (m_preparingInfoHash == key)
        clearPreparingState();
    m_lastSavedStates.remove(key);
    m_lastSavedBytes.remove(key);
    m_stream->cancelTorrentStreams(key);
    m_stream->unregisterFile("tor_" + key);
    m_torrent->remove(key, true);
    m_database->removeFileByInfoHash(key);
    m_database->shrinkMemory();
    refreshDownloads();
    const int animeId = m_currentAnime.value("anilistId").toInt();
    if (animeId > 0)
        rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
}

void Backend::playLocalFile(int episodeId, const QString &filePath, qint64 startPositionMs) {
    if (!QFileInfo::exists(filePath)) {
        setError(tr("Video file was not found."));
        return;
    }
    const QString url = m_stream->registerFile("ep_" + QString::number(episodeId), filePath);
    if (url.isEmpty()) {
        setError(tr("Could not start the local stream server."));
        return;
    }
    qint64 resumePos = startPositionMs;
    if (episodeId > 0) {
        const Database::Progress p = m_database->progressForEpisode(episodeId);
        if (resumePos < 0)
            resumePos = p.watched ? 0 : p.positionMs;
        m_lastSavedWatched = p.watched;
    } else {
        m_lastSavedWatched = false;
    }
    if (resumePos < 0)
        resumePos = 0;

    clearPreparingState();
    m_playingEpisodeId = episodeId;
    m_lastSavedPositionMs = -1;
    m_lastSavedDurationMs = -1;
    const Database::Episode ep = m_database->episodeById(episodeId);
    const Database::Anime anime = ep.animeId > 0 ? m_database->animeByAnilistId(ep.animeId) : Database::Anime{};
    const QString animeTitle = pickDisplayTitle(anime.titleRomaji, anime.titleEnglish);
    m_playerTitle = animeTitle.isEmpty() ? QFileInfo(filePath).fileName()
                                         : QString("%1 — %2").arg(animeTitle, ep.title);
    m_playerSubtitle = tr("Local file");
    m_playerCoverUrl = m_imageCache ? m_imageCache->cachedUrl(anime.coverUrl) : QString();
    emit playerTitleChanged();

    const QString slang = (m_subtitleLanguage == "none") ? QString() : m_subtitleLanguage;
    m_player->play(url, resumePos, m_playerTitle, slang);
    setStatus(tr("Playing %1.").arg(m_playerTitle));
}

void Backend::pausePlayer() {
    m_player->pause();
}

void Backend::resumePlayer() {
    m_player->resume();
}

void Backend::stopPlayer() {
    m_player->stop();
}

void Backend::seekPlayer(qint64 positionMs) {
    m_player->seek(positionMs);
}

void Backend::seekPlayerRelative(qint64 deltaMs) {
    m_player->seekRelative(deltaMs);
}

int Backend::playerVolume() const {
    return m_player->volume();
}

bool Backend::playerMuted() const {
    return m_player->muted();
}

QVariantList Backend::playerAudioTracks() const {
    return m_player->audioTracks();
}

QVariantList Backend::playerSubtitleTracks() const {
    return m_player->subtitleTracks();
}

void Backend::setPlayerVolume(int volume) {
    m_player->setVolume(volume);
}

void Backend::setPlayerMuted(bool muted) {
    m_player->setMuted(muted);
}

void Backend::setPlayerAudioTrack(int id) {
    m_player->setAudioTrack(id);
}

void Backend::setPlayerSubtitleTrack(int id) {
    m_player->setSubtitleTrack(id);
}

void Backend::setPlayerSubtitleMarginY(int marginPx) {
    m_player->setSubtitleMarginY(marginPx);
}

void Backend::attachMpvItem(QObject *item) {
    if (auto *mpvItem = qobject_cast<MpvItem *>(item))
        m_player->attachMpvItem(mpvItem);
}

QVariantMap Backend::findCachedAnimeMap(int anilistId) const {
    if (m_currentAnime.value("anilistId").toInt() == anilistId)
        return m_currentAnime;
    for (const auto &v : m_trending) {
        const QVariantMap m = v.toMap();
        if (m.value("anilistId").toInt() == anilistId)
            return m;
    }
    for (const auto &v : m_seasonal) {
        const QVariantMap m = v.toMap();
        if (m.value("anilistId").toInt() == anilistId)
            return m;
    }
    for (const auto &v : m_searchResults) {
        const QVariantMap m = v.toMap();
        if (m.value("anilistId").toInt() == anilistId)
            return m;
    }
    return {};
}

void Backend::toggleLibrary(int anilistId) {
    if (anilistId <= 0)
        return;
    const Database::Anime existing = m_database->animeByAnilistId(anilistId);
    if (existing.anilistId > 0) {
        m_database->setInLibrary(anilistId, !existing.inLibrary);
    } else {
        const QVariantMap fallback = findCachedAnimeMap(anilistId);
        if (fallback.isEmpty())
            return;
        Database::Anime a = animeFromMap(fallback);
        a.inLibrary = true;
        m_database->upsertAnime(a, false);
    }
    refreshLibrary();
    const bool saved = isInLibrary(anilistId);
    if (m_currentAnime.value("anilistId").toInt() == anilistId && m_currentAnimeInLibrary != saved) {
        m_currentAnimeInLibrary = saved;
        m_currentAnime["inLibrary"] = saved;
        emit currentAnimeInLibraryChanged();
        emit currentAnimeChanged();
    }
    auto syncList = [anilistId, saved](QVariantList &list) {
        bool touched = false;
        for (int i = 0; i < list.size(); ++i) {
            QVariantMap m = list[i].toMap();
            if (m.value("anilistId").toInt() == anilistId && m.value("inLibrary").toBool() != saved) {
                m["inLibrary"] = saved;
                list[i] = m;
                touched = true;
            }
        }
        return touched;
    };
    if (syncList(m_trending))
        emit trendingChanged();
    if (syncList(m_seasonal))
        emit seasonalChanged();
    if (syncList(m_searchResults))
        emit searchResultsChanged();
}

bool Backend::isInLibrary(int anilistId) const {
    for (const auto &v : m_library) {
        if (v.toMap().value("anilistId").toInt() == anilistId)
            return true;
    }
    return false;
}

void Backend::toggleEpisodeWatched(int episodeId) {
    if (episodeId <= 0)
        return;
    const Database::Progress p = m_database->progressForEpisode(episodeId);
    m_database->markWatched(episodeId, !p.watched);
    refreshHistory();
    const int animeId = m_currentAnime.value("anilistId").toInt();
    if (animeId > 0)
        rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
}

void Backend::removeHistoryItem(int episodeId) {
    if (episodeId <= 0)
        return;
    m_database->removeProgress(episodeId);
    refreshHistory();
    const int animeId = m_currentAnime.value("anilistId").toInt();
    if (animeId > 0)
        rebuildCurrentEpisodes(animeId, m_currentAnime.value("episodes").toInt());
}

void Backend::refreshLibrary() {
    const QVector<Database::Anime> saved = m_database->libraryAnime();
    QVariantList next;
    next.reserve(saved.size());
    for (const auto &a : saved)
        next << decorateAnimeMap(mapFromAnime(a), false);
    if (next == m_library)
        return;
    m_library = std::move(next);
    prewarmArtwork(m_library);
    emit libraryChanged();
}

bool Backend::shouldEmitDownloads(const QVariantList &next) const {
    if (next.size() != m_downloads.size())
        return true;
    for (int i = 0; i < next.size(); ++i) {
        const QVariantMap a = next[i].toMap();
        const QVariantMap b = m_downloads[i].toMap();
        if (a.value("infoHash").toString() != b.value("infoHash").toString()
            || a.value("state").toString() != b.value("state").toString()
            || a.value("displayName").toString() != b.value("displayName").toString()
            || a.value("localCoverUrl").toString() != b.value("localCoverUrl").toString()
            || a.value("coverUrl").toString() != b.value("coverUrl").toString()
            || a.value("peers").toInt() != b.value("peers").toInt()
            || a.value("seeders").toInt() != b.value("seeders").toInt()
            || a.value("bufferReady").toBool() != b.value("bufferReady").toBool()
            || a.value("autoPlay").toBool() != b.value("autoPlay").toBool()
            || a.value("error").toString() != b.value("error").toString()
            || a.value("path").toString() != b.value("path").toString()
            || qAbs(a.value("progress").toDouble() - b.value("progress").toDouble()) >= 0.005
            || qAbs(a.value("bufferProgress").toDouble() - b.value("bufferProgress").toDouble()) >= 0.01
            || qAbs(a.value("bytesDone").toDouble() - b.value("bytesDone").toDouble()) >= 64.0 * 1024.0
            || a.value("bytesTotal").toDouble() != b.value("bytesTotal").toDouble()
            || qAbs(a.value("downloadRate").toDouble() - b.value("downloadRate").toDouble()) >= 4.0 * 1024.0
            || qAbs(a.value("uploadRate").toDouble() - b.value("uploadRate").toDouble()) >= 4.0 * 1024.0) {
            return true;
        }
    }
    return false;
}

void Backend::refreshDownloads() {
    QSet<QString> seen;
    QVariantList next;
    const QVector<Database::File> files = m_database->allFiles();
    next.reserve(files.size());
    for (const auto &f : files) {
        const QString key = f.infoHash.toUpper();
        seen.insert(key);
        const TorrentEngine::DownloadStatus live = m_torrent->status(key);
        auto metaIt = m_downloadMetaCache.find(f.episodeId);
        if (metaIt == m_downloadMetaCache.end()) {
            const Database::Episode ep = f.episodeId > 0 ? m_database->episodeById(f.episodeId) : Database::Episode{};
            const Database::Anime a = ep.animeId > 0 ? m_database->animeByAnilistId(ep.animeId) : Database::Anime{};
            EpisodeMeta meta;
            meta.animeTitle = pickDisplayTitle(a.titleRomaji, a.titleEnglish);
            meta.episodeNumber = ep.number;
            meta.episodeTitle = ep.title;
            meta.remoteCoverUrl = a.coverUrl;
            meta.coverUrl = m_imageCache ? m_imageCache->cachedUrl(a.coverUrl) : QString();
            metaIt = m_downloadMetaCache.insert(f.episodeId, meta);
        }
        const EpisodeMeta &meta = metaIt.value();
        const QString state = live.infoHash.isEmpty() ? f.state : live.state;
        const QString path = !live.filePath.isEmpty() ? live.filePath : f.path;
        const qint64 done = live.infoHash.isEmpty() ? f.bytesDone : live.bytesDone;
        const qint64 total = live.bytesTotal > 0 ? live.bytesTotal : f.bytesTotal;
        const qreal progress = total > 0 ? qBound<qreal>(0.0, qreal(done) / total, 1.0)
                                         : (state == "completed" ? 1.0 : 0.0);
        const QString fileBase = !path.isEmpty() ? QFileInfo(path).completeBaseName() : QString();
        const QString fallbackName = !meta.animeTitle.isEmpty()
                                         ? (meta.episodeNumber > 0
                                                ? QString("%1 — %2").arg(meta.animeTitle, meta.episodeTitle)
                                                : meta.animeTitle)
                                         : (!fileBase.isEmpty() ? fileBase : key.left(8));
        const QString displayName = !live.name.isEmpty() ? live.name : fallbackName;
        next << QVariantMap{
            {"id", f.id},
            {"episodeId", f.episodeId},
            {"animeTitle", meta.animeTitle},
            {"episodeNumber", meta.episodeNumber},
            {"episodeTitle", meta.episodeTitle},
            {"coverUrl", meta.remoteCoverUrl},
            {"remoteCoverUrl", meta.remoteCoverUrl},
            {"localCoverUrl", meta.coverUrl},
            {"displayName", displayName},
            {"name", displayName},
            {"infoHash", key},
            {"path", path},
            {"state", state},
            {"progress", progress},
            {"bytesDone", static_cast<qreal>(done)},
            {"bytesTotal", static_cast<qreal>(total)},
            {"peers", live.peers},
            {"seeders", live.seeders},
            {"downloadRate", live.downloadRate},
            {"uploadRate", live.uploadRate},
            {"bufferProgress", live.bufferProgress},
            {"bufferReady", live.bufferReady},
            {"error", live.error},
            {"autoPlay", m_autoPlayHashes.contains(key)},
        };
    }

    // Include any torrents loaded directly from resume data without a DB row.
    const QVariantList liveAll = m_torrent->allStatuses();
    for (const auto &v : liveAll) {
        QVariantMap m = v.toMap();
        const QString key = m.value("infoHash").toString().toUpper();
        if (seen.contains(key))
            continue;
        const QString name = !m.value("name").toString().isEmpty()
                                 ? m.value("name").toString()
                                 : QFileInfo(m.value("filePath").toString()).completeBaseName();
        m["animeTitle"] = name;
        m["displayName"] = name;
        m["name"] = name;
        m["episodeNumber"] = 0;
        m["episodeTitle"] = QString();
        m["coverUrl"] = QString();
        m["remoteCoverUrl"] = QString();
        m["localCoverUrl"] = QString();
        m["path"] = m.value("filePath");
        m["autoPlay"] = m_autoPlayHashes.contains(key);
        next << m;
    }

    if (!shouldEmitDownloads(next))
        return;
    m_downloads = std::move(next);
    emit downloadsChanged();
}

void Backend::refreshHistory() {
    auto convert = [this](const QVector<Database::HistoryEntry> &entries, bool prefetch) {
        QVariantList out;
        out.reserve(entries.size());
        for (const auto &h : entries) {
            const qreal ratio = (h.durationMs > 0)
                                    ? qBound<qreal>(0.0, qreal(h.positionMs) / h.durationMs, 1.0)
                                    : 0.0;
            QString localCover = resolveImageUrl(m_imageCache, h.coverUrl, prefetch);
            out << QVariantMap{
                {"episodeId", h.episodeId},
                {"animeId", h.animeId},
                {"animeTitle", pickDisplayTitle(h.titleRomaji, h.titleEnglish)},
                {"episodeNumber", h.episodeNumber},
                {"episodeTitle", h.episodeTitle},
                {"coverUrl", h.coverUrl},
                {"remoteCoverUrl", h.coverUrl},
                {"localCoverUrl", localCover},
                {"positionMs", static_cast<qreal>(h.positionMs)},
                {"durationMs", static_cast<qreal>(h.durationMs)},
                {"progress", h.watched ? 1.0 : ratio},
                {"watched", h.watched},
                {"updatedAt", h.updatedAt},
            };
        }
        return out;
    };

    const QVariantList nextContinue = convert(m_database->continueWatching(20), true);
    if (nextContinue != m_continueWatching) {
        m_continueWatching = nextContinue;
        emit continueWatchingChanged();
    }
    const QVariantList nextHistory = convert(m_database->watchHistory(100), false);
    if (nextHistory != m_watchHistory) {
        m_watchHistory = nextHistory;
        emit watchHistoryChanged();
    }
}

void Backend::saveProgress(int episodeId, qint64 positionMs, qint64 durationMs, bool force) {
    const qint64 effectiveDuration = (durationMs > 0) ? durationMs : m_lastSavedDurationMs;
    const bool watched = m_lastSavedWatched
                         || (effectiveDuration > 0 && positionMs >= static_cast<qint64>(effectiveDuration * 0.9));
    const bool watchedChanged = (watched != m_lastSavedWatched);
    const bool durationChanged = (m_lastSavedDurationMs <= 0 && effectiveDuration > 0)
                                 || (effectiveDuration > 0 && qAbs(effectiveDuration - m_lastSavedDurationMs) >= 1000);
    const bool movedEnough = (m_lastSavedPositionMs < 0)
                             || (qAbs(positionMs - m_lastSavedPositionMs) >= 3000);
    if (!force && !watchedChanged && !durationChanged && !movedEnough)
        return;

    Database::Progress p = m_database->progressForEpisode(episodeId);
    p.episodeId = episodeId;
    p.positionMs = positionMs;
    if (effectiveDuration > 0)
        p.durationMs = effectiveDuration;
    if (watched)
        p.watched = true;

    m_lastSavedPositionMs = positionMs;
    m_lastSavedDurationMs = p.durationMs;
    m_lastSavedWatched = p.watched;
    m_database->upsertProgress(p);
    refreshHistory();
}

QString Backend::formatDuration(qint64 ms) const {
    const qint64 totalSeconds = qMax<qint64>(0, ms / 1000);
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    if (hours > 0)
        return QString("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QChar('0'))
            .arg(seconds, 2, 10, QChar('0'));
    return QString("%1:%2").arg(minutes).arg(seconds, 2, 10, QChar('0'));
}

QString Backend::formatBytes(qreal bytes) const {
    if (bytes <= 0)
        return QStringLiteral("0 B");
    static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    int idx = 0;
    double value = bytes;
    while (value >= 1024.0 && idx < 4) {
        value /= 1024.0;
        ++idx;
    }
    return QString("%1 %2").arg(value, 0, 'f', idx == 0 ? 0 : 1).arg(QLatin1String(units[idx]));
}

QString Backend::formatSpeed(qreal bytesPerSec) const {
    return formatBytes(qMax<qreal>(0.0, bytesPerSec)) + "/s";
}

void Backend::applyTrendingForTest(const QVariantList &items) {
    cacheAnimeList(items);
    m_trending.clear();
    m_trending.reserve(items.size());
    for (const auto &v : items)
        m_trending << decorateAnimeMap(v.toMap(), false);
    prewarmArtwork(m_trending, true, 5);
    emit trendingChanged();
}

void Backend::applySeasonalForTest(const QVariantList &items) {
    cacheAnimeList(items);
    m_seasonal.clear();
    m_seasonal.reserve(items.size());
    for (const auto &v : items)
        m_seasonal << decorateAnimeMap(v.toMap(), false);
    prewarmArtwork(m_seasonal);
    emit seasonalChanged();
}

void Backend::applySearchResultsForTest(const QVariantList &items) {
    cacheAnimeList(items);
    m_searchResults.clear();
    m_searchResults.reserve(items.size());
    for (const auto &v : items)
        m_searchResults << decorateAnimeMap(v.toMap(), false);
    prewarmArtwork(m_searchResults);
    emit searchResultsChanged();
}

void Backend::applyDetailsForTest(const QVariantMap &details) {
    cacheAnimeMap(details);
    const int id = details.value("anilistId", details.value("id")).toInt();
    const Database::Anime stored = m_database->animeByAnilistId(id);
    m_currentAnime = decorateAnimeMap(details, false);
    m_currentAnimeInLibrary = stored.inLibrary;
    prewarmArtwork({m_currentAnime}, true, 1);
    emit currentAnimeChanged();
    emit currentAnimeInLibraryChanged();
    rebuildCurrentEpisodes(id, details.value("episodes").toInt());
}

void Backend::rebuildQualityBuckets() {
    struct Bucket {
        QVariantMap best;
        int count = 0;
    };
    QHash<QString, Bucket> subMap;
    QHash<QString, Bucket> dubMap;

    for (const auto &v : m_releases) {
        const QVariantMap m = v.toMap();
        const bool dual = m.value("dualAudio").toBool();
        const bool hasAudioFlags = m.contains("hasSub") || m.contains("hasDub") || m.contains("dualAudio");
        const bool hasSub = hasAudioFlags ? (m.value("hasSub").toBool() || dual) : true;
        const bool hasDub = hasAudioFlags ? (m.value("hasDub").toBool() || dual) : false;
        const QString quality = normalizeQuality(m.value("resolution").toString());

        auto add = [&](QHash<QString, Bucket> &map, bool preferPureSub) {
            auto it = map.find(quality);
            if (it == map.end()) {
                map.insert(quality, Bucket{m, 1});
            } else {
                it->count += 1;
                if (isBetterBucketCandidate(m, it->best, preferPureSub))
                    it->best = m;
            }
        };
        if (hasSub)
            add(subMap, true);
        if (hasDub)
            add(dubMap, false);
    }

    auto finalize = [this](const QHash<QString, Bucket> &map) {
        QStringList keys = map.keys();
        std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) {
            return qualityRank(a) < qualityRank(b);
        });
        QVariantList out;
        out.reserve(keys.size());
        for (const QString &k : keys) {
            const Bucket &b = map.value(k);
            QVariantMap entry = b.best;
            entry["resolution"] = k;
            entry["qualityLabel"] = k;
            entry["altCount"] = b.count;
            entry["recommended"] = false;
            if (entry.value("sizeText").toString().isEmpty() && entry.value("size").toDouble() > 0)
                entry["sizeText"] = formatBytes(entry.value("size").toDouble());
            if (entry.value("audioLabel").toString().isEmpty()) {
                const bool dual = entry.value("dualAudio").toBool();
                const bool dubOnly = entry.value("hasDub").toBool() && !entry.value("hasSub").toBool();
                entry["audioLabel"] = dual ? QStringLiteral("Dual Audio")
                                           : (dubOnly ? QStringLiteral("Dub") : QStringLiteral("Sub"));
            }
            out << entry;
        }
        return out;
    };

    m_subQualities = finalize(subMap);
    m_dubQualities = finalize(dubMap);

    const QString pref = normalizeQuality(m_preferredQuality);
    auto markRecommended = [&pref](QVariantList &list) {
        if (list.isEmpty())
            return false;
        int chosen = -1;
        for (int i = 0; i < list.size(); ++i) {
            if (list[i].toMap().value("qualityLabel").toString() == pref) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0)
            chosen = 0;
        QVariantMap item = list[chosen].toMap();
        item["recommended"] = true;
        list[chosen] = item;
        return true;
    };
    if (!markRecommended(m_subQualities))
        markRecommended(m_dubQualities);
}

void Backend::applyReleasesForTest(const QVariantList &releases, const QString &error) {
    m_releasesLoading = false;
    emit releasesLoadingChanged();
    m_releasesError = error;
    emit releasesErrorChanged();
    m_releases.clear();
    for (int i = 0; i < releases.size(); ++i) {
        QVariantMap m = releases[i].toMap();
        m["recommended"] = (i == 0);
        m_releases << m;
    }
    rebuildQualityBuckets();
    emit releasesChanged();

    if (m_autoStreamBest) {
        const int epIndex = m_autoStreamEpisodeIndex;
        m_autoStreamBest = false;
        m_autoStreamEpisodeIndex = -1;
        if (epIndex >= 0 && epIndex < m_currentEpisodes.size())
            setSelectedEpisodeIndex(epIndex);

        QVariantMap best;
        for (const auto &v : m_releases) {
            const QVariantMap m = v.toMap();
            if (!m.value("magnetLink").toString().isEmpty() && m.value("seeders").toInt() > 0) {
                best = m;
                break;
            }
        }
        if (best.isEmpty()) {
            for (const auto &v : m_releases) {
                const QVariantMap m = v.toMap();
                if (!m.value("magnetLink").toString().isEmpty()) {
                    best = m;
                    break;
                }
            }
        }

        if (!error.isEmpty() || best.isEmpty()) {
            clearPreparingState();
            const QString msg = !error.isEmpty()
                                    ? error
                                    : tr("No matching releases found for this episode. Try a manual search.");
            m_releasesError = msg;
            emit releasesErrorChanged();
            setError(msg);
            if (!m_releaseSheetOpen) {
                m_releaseSheetOpen = true;
                emit releaseSheetOpenChanged();
            }
            return;
        }

        beginTorrentForRelease(best, true);
        return;
    }

    if (error.isEmpty())
        setStatus(tr("%n release(s) found", "", m_releases.size()));
}
