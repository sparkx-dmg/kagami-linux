// Torrent engine — real BitTorrent downloads & streaming via libtorrent-rasterbar.
#include "torrentengine.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QMutex>
#include <QPointer>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include <atomic>

#include "sourceadapter.h"

#ifdef HAVE_LIBTORRENT
#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/announce_entry.hpp>
#include <libtorrent/download_priority.hpp>
#include <libtorrent/error_code.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/read_resume_data.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/session_params.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/time.hpp>
#include <libtorrent/torrent_flags.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/torrent_status.hpp>
#include <libtorrent/write_resume_data.hpp>
#include <sstream>
#include <string>
#include <vector>
#endif

namespace {

constexpr qint64 kHeadBufferBytes = 1 * 1024 * 1024;
constexpr qint64 kStreamAheadBytes = 8 * 1024 * 1024;
constexpr qint64 kStallTimeoutMs = 30000;
constexpr qint64 kStallReannounceMs = 60000;
constexpr qint64 kResumeIntervalMs = 30000;
constexpr int kActivePollIntervalMs = 1000;
constexpr int kSlowPollIntervalMs = 3000;

bool statusMeaningfullyChanged(const TorrentEngine::DownloadStatus &prev,
                               const TorrentEngine::DownloadStatus &next) {
    return prev.infoHash != next.infoHash
           || prev.name != next.name
           || prev.filePath != next.filePath
           || prev.state != next.state
           || prev.hasMetadata != next.hasMetadata
           || prev.bufferReady != next.bufferReady
           || prev.peers != next.peers
           || prev.seeders != next.seeders
           || prev.bytesDone != next.bytesDone
           || prev.bytesTotal != next.bytesTotal
           || prev.error != next.error
           || qAbs(prev.progress - next.progress) >= 0.001
           || qAbs(prev.bufferProgress - next.bufferProgress) >= 0.005
           || qAbs(prev.downloadRate - next.downloadRate) >= 1024.0
           || qAbs(prev.uploadRate - next.uploadRate) >= 1024.0;
}

bool isVideoFileName(const QString &name) {
    const QString ext = QFileInfo(name).suffix().toLower();
    return ext == "mkv" || ext == "mp4" || ext == "webm" || ext == "avi" || ext == "m4v";
}

bool isSafeInfoHashKey(const QString &key) {
    if (key.isEmpty() || key == "." || key == "..")
        return false;
    return !key.contains('/') && !key.contains('\\') && !key.contains('\0');
}

#ifdef HAVE_LIBTORRENT
QString hashToHex(const lt::info_hash_t &hashes) {
    std::ostringstream oss;
    oss << hashes.get_best();
    return QString::fromStdString(oss.str()).toUpper();
}

const QStringList &defaultTrackers() {
    static const QStringList trackers = {
        QStringLiteral("http://nyaa.tracker.wf:7777/announce"),
        QStringLiteral("udp://open.stealth.si:80/announce"),
        QStringLiteral("udp://tracker.opentrackr.org:1337/announce"),
        QStringLiteral("udp://exodus.desync.com:6969/announce"),
        QStringLiteral("udp://tracker.torrent.eu.org:451/announce"),
        QStringLiteral("udp://tracker.dler.org:6969/announce"),
        QStringLiteral("udp://open.demonii.com:1337/announce"),
        QStringLiteral("udp://tracker.internetwarriors.net:1337/announce"),
    };
    return trackers;
}

void mergeTrackers(std::vector<std::string> &trackers, std::vector<int> &tiers,
                   const std::vector<std::string> &extra) {
    QSet<QString> seen;
    int nextTier = 0;
    if (tiers.size() < trackers.size())
        tiers.resize(trackers.size(), 0);
    for (std::size_t i = 0; i < trackers.size(); ++i) {
        const QString normalized = QString::fromStdString(trackers[i]).trimmed().toLower();
        if (!normalized.isEmpty())
            seen.insert(normalized);
        nextTier = qMax(nextTier, tiers[i] + 1);
    }

    auto appendUnique = [&](const QString &raw) {
        const QString trimmed = raw.trimmed();
        const QString normalized = trimmed.toLower();
        if (trimmed.isEmpty() || seen.contains(normalized))
            return;
        seen.insert(normalized);
        trackers.push_back(trimmed.toStdString());
        tiers.push_back(nextTier++);
    };

    for (const std::string &url : extra)
        appendUnique(QString::fromStdString(url));
    for (const QString &url : defaultTrackers())
        appendUnique(url);
}

void ensureHandleTrackers(const lt::torrent_handle &h, const std::vector<std::string> &extra) {
    if (!h.is_valid())
        return;
    QSet<QString> seen;
    int nextTier = 0;
    for (const lt::announce_entry &entry : h.trackers()) {
        const QString normalized = QString::fromStdString(entry.url).trimmed().toLower();
        if (!normalized.isEmpty())
            seen.insert(normalized);
        nextTier = qMax(nextTier, entry.tier + 1);
    }

    auto addMissing = [&](const QString &raw) {
        const QString trimmed = raw.trimmed();
        const QString normalized = trimmed.toLower();
        if (trimmed.isEmpty() || seen.contains(normalized))
            return;
        seen.insert(normalized);
        lt::announce_entry entry(trimmed.toStdString());
        entry.tier = static_cast<std::uint8_t>(qMin(nextTier++, 255));
        h.add_tracker(entry);
    };

    for (const std::string &url : extra)
        addMissing(QString::fromStdString(url));
    for (const QString &url : defaultTrackers())
        addMissing(url);
}

// Strict initial playback buffer: first piece(s) covering min(1 MiB, fileSize)
// plus the very last piece (for MKV Cues / MP4 moov), deduplicated.
std::vector<lt::piece_index_t> initialBufferPieces(const lt::torrent_info &ti,
                                                   int fileIndex, qint64 fileSize) {
    std::vector<lt::piece_index_t> pieces;
    const int pieceLen = ti.piece_length();
    const int numPieces = ti.num_pieces();
    if (fileIndex < 0 || fileSize <= 0 || pieceLen <= 0 || numPieces <= 0)
        return pieces;

    const qint64 headLen = qMin(kHeadBufferBytes, fileSize);
    const lt::peer_request headReq = ti.map_file(lt::file_index_t{fileIndex}, 0, 1);
    const int headCount = static_cast<int>(
        qMax<qint64>(1, (headLen + headReq.start + pieceLen - 1) / pieceLen));
    for (int i = 0; i < headCount; ++i) {
        const int idx = static_cast<int>(headReq.piece) + i;
        if (idx >= numPieces)
            break;
        pieces.push_back(lt::piece_index_t{idx});
    }

    const lt::peer_request tailReq = ti.map_file(lt::file_index_t{fileIndex}, fileSize - 1, 1);
    if (static_cast<int>(tailReq.piece) >= 0 && static_cast<int>(tailReq.piece) < numPieces) {
        if (std::find(pieces.begin(), pieces.end(), tailReq.piece) == pieces.end())
            pieces.push_back(tailReq.piece);
    }
    return pieces;
}
#endif

} // namespace

QString TorrentEngine::extractInfoHash(const QString &magnetLink) {
    const QString prefix = "urn:btih:";
    int idx = magnetLink.indexOf(prefix, 0, Qt::CaseInsensitive);
    if (idx < 0)
        return {};
    idx += prefix.size();
    QString hash = magnetLink.mid(idx);
    const int amp = hash.indexOf('&');
    if (amp >= 0)
        hash = hash.left(amp);
    return hash.trimmed().toUpper();
}

QString TorrentEngine::sanitizeRelativePath(const QString &rawPath) {
    QString normalized = rawPath;
    normalized.replace('\\', '/');
    if (normalized.isEmpty() || normalized.startsWith('/'))
        return {};
    if (normalized.contains('\0'))
        return {};
    const QString cleaned = QDir::cleanPath(normalized);
    if (cleaned.isEmpty() || cleaned == "." || cleaned == ".."
        || cleaned.startsWith("../") || cleaned.startsWith('/')) {
        return {};
    }
    return cleaned;
}

#ifdef HAVE_LIBTORRENT

struct TorrentEntry {
    lt::torrent_handle handle;
    int desiredEpisode = 0;
    int fileIndex = -1;
    qint64 fileSize = 0;
    bool fileConfigured = false;
    bool manuallyPaused = false;
    bool wifiPaused = false;
    bool completed = false;
    bool streaming = false;
    bool streamShifted = false;
    bool errorReported = false;
    qint64 streamCursorOffset = 0;
    qint64 lastBytesDone = 0;
    qint64 lastProgressMs = 0;
    qint64 lastReannounceMs = 0;
    qint64 lastResumeSaveMs = 0;
    QString displayName;
    QString lastError;
};

struct TorrentEngine::Impl {
    struct AlertBridge {
        QMutex mutex;
        QPointer<TorrentEngine> engine;
        std::atomic_bool queued{false};
    };

    std::unique_ptr<lt::session> session;
    std::shared_ptr<AlertBridge> alertBridge = std::make_shared<AlertBridge>();
    QHash<QString, TorrentEntry> entries;
    QTimer updateTimer;
    QSet<QString> removedHashes;
};

TorrentEngine::TorrentEngine(QObject *parent)
    : QObject(parent), m_impl(std::make_unique<Impl>()) {
    m_available = true;
    m_impl->alertBridge->engine = this;

    lt::settings_pack pack;
    pack.set_str(lt::settings_pack::user_agent, "Kagami/0.1");
    pack.set_str(lt::settings_pack::dht_bootstrap_nodes,
                 "router.bittorrent.com:6881,"
                 "router.utorrent.com:6881,"
                 "dht.transmissionbt.com:6881,"
                 "dht.libtorrent.org:25401");
    pack.set_bool(lt::settings_pack::enable_dht, true);
    pack.set_bool(lt::settings_pack::enable_lsd, true);
    pack.set_bool(lt::settings_pack::enable_upnp, true);
    pack.set_bool(lt::settings_pack::enable_natpmp, true);
    pack.set_bool(lt::settings_pack::announce_to_all_trackers, true);
    pack.set_bool(lt::settings_pack::announce_to_all_tiers, true);
    pack.set_int(lt::settings_pack::aio_threads, 2);
    pack.set_int(lt::settings_pack::hashing_threads, 1);
    pack.set_int(lt::settings_pack::file_pool_size, 12);
    pack.set_int(lt::settings_pack::max_queued_disk_bytes, 4 * 1024 * 1024);
    pack.set_int(lt::settings_pack::checking_mem_usage, 256);
    pack.set_int(lt::settings_pack::alert_queue_size, 512);
    pack.set_int(lt::settings_pack::connections_limit, 80);
    pack.set_int(lt::settings_pack::connection_speed, 20);
    pack.set_int(lt::settings_pack::request_timeout, 10);
    pack.set_int(lt::settings_pack::peer_connect_timeout, 7);
    pack.set_int(lt::settings_pack::active_downloads, 4);
    pack.set_int(lt::settings_pack::active_limit, 8);
    pack.set_int(lt::settings_pack::active_dht_limit, 8);
    pack.set_int(lt::settings_pack::active_tracker_limit, 8);
    pack.set_int(lt::settings_pack::active_lsd_limit, 4);
    pack.set_int(lt::settings_pack::dht_upload_rate_limit, 4000);
    pack.set_int(lt::settings_pack::max_peerlist_size, 1000);
    pack.set_int(lt::settings_pack::max_paused_peerlist_size, 200);
    pack.set_int(lt::settings_pack::max_out_request_queue, 500);
    pack.set_int(lt::settings_pack::max_allowed_in_request_queue, 250);
    pack.set_int(lt::settings_pack::max_web_seed_connections, 2);
    pack.set_int(lt::settings_pack::close_file_interval, 120);
    pack.set_int(lt::settings_pack::stop_tracker_timeout, 2);
    pack.set_int(lt::settings_pack::send_buffer_watermark, 512 * 1024);
    pack.set_int(lt::settings_pack::send_buffer_low_watermark, 64 * 1024);
    pack.set_int(lt::settings_pack::send_buffer_watermark_factor, 50);
    pack.set_int(lt::settings_pack::unchoke_slots_limit, 8);
    pack.set_int(lt::settings_pack::alert_mask,
                 lt::alert_category::error
                     | lt::alert_category::status
                     | lt::alert_category::storage
                     | lt::alert_category::piece_progress
                     | lt::alert_category::tracker);

    m_impl->session = std::make_unique<lt::session>(pack);
    // Wake the Qt event loop immediately when pieces finish so HTTP range
    // streaming responds without polling delay.
    std::shared_ptr<Impl::AlertBridge> bridge = m_impl->alertBridge;
    m_impl->session->set_alert_notify([bridge] {
        if (bridge->queued.exchange(true, std::memory_order_acq_rel))
            return;
        QPointer<TorrentEngine> engine;
        {
            QMutexLocker lock(&bridge->mutex);
            engine = bridge->engine;
        }
        if (!engine) {
            bridge->queued.store(false, std::memory_order_release);
            return;
        }
        if (!QMetaObject::invokeMethod(engine.data(), [bridge, engine] {
                bridge->queued.store(false, std::memory_order_release);
                if (engine)
                    engine->processAlerts();
            }, Qt::QueuedConnection)) {
            bridge->queued.store(false, std::memory_order_release);
        }
    });

    m_impl->updateTimer.setInterval(kActivePollIntervalMs);
    connect(&m_impl->updateTimer, &QTimer::timeout, this, &TorrentEngine::pollUpdates);
}

TorrentEngine::~TorrentEngine() {
    if (m_impl) {
        m_impl->updateTimer.stop();
        if (m_impl->alertBridge) {
            QMutexLocker lock(&m_impl->alertBridge->mutex);
            m_impl->alertBridge->engine = nullptr;
            m_impl->alertBridge->queued.store(false, std::memory_order_release);
        }
        if (m_impl->session) {
            m_impl->session->set_alert_notify({});
            saveAllResumeData(true);
            m_impl->entries.clear();
            m_impl->session.reset();
        }
    }
}

void TorrentEngine::configure(const QString &downloadDir, const QString &resumeDir) {
    m_downloadDir = downloadDir;
    m_resumeDir = resumeDir;
    if (!m_downloadDir.isEmpty())
        QDir().mkpath(m_downloadDir);
    if (!m_resumeDir.isEmpty())
        QDir().mkpath(m_resumeDir);
}

void TorrentEngine::setSeedAfterComplete(bool seed) {
    if (m_seedAfterComplete == seed)
        return;
    m_seedAfterComplete = seed;
    for (auto it = m_impl->entries.begin(); it != m_impl->entries.end(); ++it) {
        TorrentEntry &e = it.value();
        if (!e.handle.is_valid() || !e.completed || e.manuallyPaused || e.wifiPaused)
            continue;
        if (seed) {
            e.handle.set_flags(lt::torrent_flags::auto_managed);
            e.handle.resume();
        } else {
            e.handle.unset_flags(lt::torrent_flags::auto_managed);
            e.handle.pause();
        }
    }
    if (seed)
        startIdleAwareTimers();
    else
        stopTimersIfIdle();
}

void TorrentEngine::setWifiPaused(bool paused) {
    if (m_wifiPaused == paused)
        return;
    m_wifiPaused = paused;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = m_impl->entries.begin(); it != m_impl->entries.end(); ++it) {
        const QString &hash = it.key();
        TorrentEntry &e = it.value();
        if (!e.handle.is_valid() || e.completed || e.manuallyPaused)
            continue;
        if (paused) {
            if (e.wifiPaused)
                continue;
            e.wifiPaused = true;
            e.handle.unset_flags(lt::torrent_flags::auto_managed);
            e.handle.pause(lt::torrent_handle::graceful_pause);
            if (m_downloads.contains(hash)) {
                m_downloads[hash].state = "paused";
                m_downloads[hash].downloadRate = 0;
                m_downloads[hash].uploadRate = 0;
                m_downloads[hash].peers = 0;
                emit statusChanged(m_downloads[hash]);
            }
        } else if (e.wifiPaused) {
            e.wifiPaused = false;
            e.lastProgressMs = now;
            e.handle.set_flags(lt::torrent_flags::auto_managed);
            e.handle.resume();
            if (m_downloads.contains(hash)) {
                m_downloads[hash].state = e.handle.status(lt::status_flags_t{}).has_metadata ? "downloading" : "fetching_metadata";
                emit statusChanged(m_downloads[hash]);
            }
        }
    }
    if (!paused)
        startIdleAwareTimers();
    else
        stopTimersIfIdle();
}

void TorrentEngine::startIdleAwareTimers() {
    updatePollInterval();
}

void TorrentEngine::stopTimersIfIdle() {
    updatePollInterval();
}

void TorrentEngine::updatePollInterval() {
    if (!m_impl)
        return;
    bool anyActive = false;
    bool anyFast = false;
    for (auto it = m_impl->entries.constBegin(); it != m_impl->entries.constEnd(); ++it) {
        const TorrentEntry &e = it.value();
        if (!e.handle.is_valid())
            continue;
        if (e.manuallyPaused || e.wifiPaused)
            continue;
        if (e.completed && !m_seedAfterComplete)
            continue;
        anyActive = true;
        if (!e.completed) {
            const QString state = m_downloads.value(it.key()).state;
            if (e.streaming || state != "stalled")
                anyFast = true;
        }
    }
    if (!anyActive) {
        if (m_impl->updateTimer.isActive())
            m_impl->updateTimer.stop();
        return;
    }
    const int desired = anyFast ? kActivePollIntervalMs : kSlowPollIntervalMs;
    if (m_impl->updateTimer.interval() != desired)
        m_impl->updateTimer.setInterval(desired);
    if (!m_impl->updateTimer.isActive())
        m_impl->updateTimer.start();
}

void TorrentEngine::writeResumeFile(const QString &infoHash, const QByteArray &data) {
    if (m_resumeDir.isEmpty() || infoHash.isEmpty() || data.isEmpty())
        return;
    const QString key = infoHash.toUpper();
    if (!isSafeInfoHashKey(key))
        return;
    // Ignore late in-flight save_resume_data alerts for deleted torrents.
    if (!m_impl || m_impl->removedHashes.contains(key) || !m_impl->entries.contains(key))
        return;
    QDir().mkpath(m_resumeDir);
    QSaveFile file(m_resumeDir + "/" + key + ".fastresume");
    file.setDirectWriteFallback(false);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(data);
        file.commit();
    }
}

void TorrentEngine::saveAllResumeData(bool waitForFlush) {
    if (!m_impl || !m_impl->session)
        return;
    int outstanding = 0;
    for (auto it = m_impl->entries.begin(); it != m_impl->entries.end(); ++it) {
        if (!it.value().handle.is_valid())
            continue;
        if (!it.value().handle.status(lt::status_flags_t{}).has_metadata)
            continue;
        it.value().handle.save_resume_data(
            lt::torrent_handle::save_info_dict | lt::torrent_handle::only_if_modified);
        ++outstanding;
    }
    if (!waitForFlush || outstanding == 0)
        return;

    std::vector<lt::alert *> alerts;
    const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + 1500;
    while (outstanding > 0 && QDateTime::currentMSecsSinceEpoch() < deadline) {
        (void)m_impl->session->wait_for_alert(lt::milliseconds(25));
        alerts.clear();
        m_impl->session->pop_alerts(&alerts);
        for (lt::alert *a : alerts) {
            if (auto *rd = lt::alert_cast<lt::save_resume_data_alert>(a)) {
                const QString hash = hashToHex(rd->handle.info_hashes());
                if (!m_impl->removedHashes.contains(hash) && m_impl->entries.contains(hash)) {
                    const auto buf = lt::write_resume_data_buf(rd->params);
                    writeResumeFile(hash, QByteArray(buf.data(), static_cast<qsizetype>(buf.size())));
                }
                --outstanding;
            } else if (lt::alert_cast<lt::save_resume_data_failed_alert>(a)) {
                --outstanding;
            }
        }
    }
}

void TorrentEngine::loadResumeFiles() {
    if (m_resumeDir.isEmpty() || m_downloadDir.isEmpty())
        return;
    const QStringList files = QDir(m_resumeDir).entryList({"*.fastresume"}, QDir::Files);
    for (const QString &fileName : files) {
        QFile file(m_resumeDir + "/" + fileName);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QByteArray bytes = file.readAll();
        lt::error_code ec;
        lt::add_torrent_params atp = lt::read_resume_data(
            lt::span<const char>(bytes.constData(), static_cast<std::size_t>(bytes.size())), ec);
        if (ec) {
            qWarning() << "TorrentEngine: ignoring corrupt resume file" << fileName << ec.message().c_str();
            continue;
        }
        const QString fileHash = QFileInfo(fileName).completeBaseName().toUpper();
        const QString parsedHash = hashToHex(atp.info_hashes);
        const QString hash = !parsedHash.isEmpty() ? parsedHash : fileHash;
        if (!isSafeInfoHashKey(hash) || (!parsedHash.isEmpty() && parsedHash != fileHash)) {
            qWarning() << "TorrentEngine: ignoring mismatched resume file" << fileName;
            continue;
        }
        if (m_impl->entries.contains(hash) || m_impl->removedHashes.contains(hash))
            continue;
        if (atp.save_path.empty())
            atp.save_path = (m_downloadDir + "/" + hash).toStdString();

        // Read pause flags BEFORE std::move(atp).
        const bool wasPaused = bool(atp.flags & lt::torrent_flags::paused)
                               && !bool(atp.flags & lt::torrent_flags::auto_managed);
        const bool pauseForWifi = m_wifiPaused && !wasPaused;
        if (pauseForWifi) {
            atp.flags |= lt::torrent_flags::paused;
            atp.flags &= ~lt::torrent_flags::auto_managed;
        }

        mergeTrackers(atp.trackers, atp.tracker_tiers, {});

        lt::torrent_handle h = m_impl->session->add_torrent(std::move(atp), ec);
        if (ec || !h.is_valid()) {
            qWarning() << "TorrentEngine: failed to restore" << hash << ec.message().c_str();
            continue;
        }

        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        TorrentEntry entry;
        entry.handle = h;
        entry.manuallyPaused = wasPaused;
        entry.wifiPaused = pauseForWifi;
        entry.lastProgressMs = now;
        entry.lastResumeSaveMs = now;
        m_impl->entries.insert(hash, entry);

        DownloadStatus s;
        s.infoHash = hash;
        s.state = (wasPaused || pauseForWifi) ? "paused" : "queued";
        m_downloads.insert(hash, s);

        if (h.status(lt::status_flags_t{}).has_metadata)
            configureSelectedFile(hash);
    }
    startIdleAwareTimers();
    pollUpdates();
}

void TorrentEngine::add(const QString &magnetLink, int desiredEpisode, const QString &displayName) {
    if (m_downloadDir.isEmpty()) {
        emit errorOccurred({}, tr("Download directory is not configured."));
        return;
    }

    lt::error_code ec;
    lt::add_torrent_params atp = lt::parse_magnet_uri(magnetLink.toStdString(), ec);
    if (ec) {
        const QString hash = extractInfoHash(magnetLink);
        emit errorOccurred(hash, tr("Invalid magnet link."));
        return;
    }

    const QString infoHash = hashToHex(atp.info_hashes);
    if (infoHash.isEmpty()) {
        emit errorOccurred({}, tr("Invalid magnet link."));
        return;
    }
    m_impl->removedHashes.remove(infoHash);

    const std::vector<std::string> magnetTrackers = atp.trackers;

    if (m_impl->entries.contains(infoHash)) {
        TorrentEntry &existing = m_impl->entries[infoHash];
        if (desiredEpisode > 0)
            existing.desiredEpisode = desiredEpisode;
        if (!displayName.isEmpty())
            existing.displayName = displayName;
        if (existing.handle.is_valid()) {
            ensureHandleTrackers(existing.handle, magnetTrackers);
            existing.manuallyPaused = false;
            existing.errorReported = false;
            existing.lastError.clear();
            if (!m_wifiPaused) {
                existing.wifiPaused = false;
                if (!existing.completed || m_seedAfterComplete) {
                    existing.handle.set_flags(lt::torrent_flags::auto_managed);
                    existing.handle.resume();
                    if (!existing.completed && existing.handle.status(lt::status_flags_t{}).num_peers == 0) {
                        existing.handle.force_reannounce();
                        existing.handle.force_dht_announce();
                    }
                }
            } else {
                existing.wifiPaused = true;
            }
            if (existing.fileConfigured && !existing.completed && !isInitialBufferReady(infoHash))
                prioritiseInitialPieces(infoHash);
        }
        startIdleAwareTimers();
        pollUpdates();
        return;
    }

    const QString saveDir = m_downloadDir + "/" + infoHash;
    QDir().mkpath(saveDir);

    // Load saved resume data if present while preserving any trackers from the magnet URI.
    const QString resumePath = m_resumeDir.isEmpty() ? QString() : (m_resumeDir + "/" + infoHash + ".fastresume");
    if (!resumePath.isEmpty() && QFileInfo::exists(resumePath)) {
        QFile rf(resumePath);
        if (rf.open(QIODevice::ReadOnly)) {
            const QByteArray buf = rf.readAll();
            lt::error_code rec;
            lt::add_torrent_params resumed = lt::read_resume_data(
                lt::span<const char>(buf.constData(), static_cast<std::size_t>(buf.size())), rec);
            if (!rec && hashToHex(resumed.info_hashes) == infoHash)
                atp = std::move(resumed);
        }
    }

    mergeTrackers(atp.trackers, atp.tracker_tiers, magnetTrackers);

    atp.save_path = saveDir.toStdString();
    atp.flags |= lt::torrent_flags::sequential_download;
    if (m_wifiPaused) {
        atp.flags |= lt::torrent_flags::paused;
        atp.flags &= ~lt::torrent_flags::auto_managed;
    } else {
        atp.flags |= lt::torrent_flags::auto_managed;
        atp.flags &= ~lt::torrent_flags::paused;
    }

    lt::torrent_handle h = m_impl->session->add_torrent(std::move(atp), ec);
    if (ec || !h.is_valid()) {
        emit errorOccurred(infoHash, tr("Could not add torrent: %1").arg(QString::fromStdString(ec.message())));
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    TorrentEntry entry;
    entry.handle = h;
    entry.desiredEpisode = desiredEpisode;
    entry.displayName = displayName;
    entry.wifiPaused = m_wifiPaused;
    entry.lastProgressMs = now;
    entry.lastResumeSaveMs = now;
    m_impl->entries.insert(infoHash, entry);

    DownloadStatus ds;
    ds.infoHash = infoHash;
    ds.name = displayName;
    ds.state = m_wifiPaused ? "paused" : "fetching_metadata";
    m_downloads.insert(infoHash, ds);
    emit statusChanged(ds);

    if (h.status(lt::status_flags_t{}).has_metadata)
        configureSelectedFile(infoHash);

    startIdleAwareTimers();
}

void TorrentEngine::pause(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    if (!m_impl->entries.contains(key))
        return;
    TorrentEntry &e = m_impl->entries[key];
    e.manuallyPaused = true;
    e.wifiPaused = false;
    if (e.handle.is_valid()) {
        e.handle.unset_flags(lt::torrent_flags::auto_managed);
        e.handle.pause(lt::torrent_handle::graceful_pause);
        if (e.handle.status(lt::status_flags_t{}).has_metadata)
            e.handle.save_resume_data(
                lt::torrent_handle::save_info_dict | lt::torrent_handle::only_if_modified);
    }
    if (m_downloads.contains(key)) {
        DownloadStatus &ds = m_downloads[key];
        const bool changed = (ds.state != "paused")
                             || (ds.downloadRate != 0)
                             || (ds.uploadRate != 0)
                             || (ds.peers != 0);
        ds.state = "paused";
        ds.downloadRate = 0;
        ds.uploadRate = 0;
        ds.peers = 0;
        if (changed)
            emit statusChanged(ds);
    }
    stopTimersIfIdle();
}

void TorrentEngine::resume(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    if (!m_impl->entries.contains(key))
        return;
    TorrentEntry &e = m_impl->entries[key];
    e.manuallyPaused = false;
    e.wifiPaused = false;
    e.errorReported = false;
    e.lastError.clear();
    e.lastProgressMs = QDateTime::currentMSecsSinceEpoch();
    if (e.handle.is_valid()) {
        e.handle.set_flags(lt::torrent_flags::auto_managed);
        e.handle.resume();
    }
    if (m_downloads.contains(key)) {
        m_downloads[key].error.clear();
        m_downloads[key].state = e.completed
                                     ? "completed"
                                     : (e.handle.status(lt::status_flags_t{}).has_metadata ? "downloading" : "fetching_metadata");
        emit statusChanged(m_downloads[key]);
    }
    startIdleAwareTimers();
}

void TorrentEngine::remove(const QString &infoHash, bool deleteFiles) {
    const QString key = infoHash.toUpper();
    if (!isSafeInfoHashKey(key))
        return;
    m_impl->removedHashes.insert(key);
    if (m_impl->entries.contains(key)) {
        TorrentEntry e = m_impl->entries.take(key);
        if (e.handle.is_valid()) {
            m_impl->session->remove_torrent(
                e.handle, deleteFiles ? lt::session::delete_files : lt::remove_flags_t{});
        }
    }
    if (!m_resumeDir.isEmpty())
        QFile::remove(m_resumeDir + "/" + key + ".fastresume");
    if (deleteFiles && !m_downloadDir.isEmpty()) {
        QDir dir(m_downloadDir + "/" + key);
        if (dir.exists())
            dir.removeRecursively();
    }
    m_downloads.remove(key);
    stopTimersIfIdle();
}

void TorrentEngine::reprioritiseForStream(const QString &infoHash) {
    const QString key = infoHash.toUpper();
    if (!m_impl->entries.contains(key))
        return;
    TorrentEntry &e = m_impl->entries[key];
    e.streaming = true;
    if (!e.handle.is_valid() || !e.fileConfigured || e.completed)
        return;
    if (isInitialBufferReady(key)) {
        shiftToSequentialStreaming(key);
    } else {
        e.streamShifted = false;
        prioritiseInitialPieces(key);
    }
    updatePollInterval();
}

void TorrentEngine::configureSelectedFile(const QString &infoHash) {
    if (m_impl->removedHashes.contains(infoHash) || !m_impl->entries.contains(infoHash))
        return;
    TorrentEntry &e = m_impl->entries[infoHash];
    if (!e.handle.is_valid() || e.fileConfigured)
        return;
    std::shared_ptr<const lt::torrent_info> ti = e.handle.torrent_file();
    if (!ti || ti->num_files() <= 0)
        return;

    const lt::file_storage &fs = ti->layout();
    int bestIndex = -1;
    int bestScore = -1;
    qint64 bestSize = -1;
    QString bestRelPath;

    for (lt::file_index_t idx{0}; idx < lt::file_index_t{fs.num_files()}; ++idx) {
        const QString rel = sanitizeRelativePath(QString::fromStdString(fs.file_path(idx)));
        if (rel.isEmpty()) {
            e.handle.unset_flags(lt::torrent_flags::auto_managed);
            e.handle.pause();
            e.lastError = tr("Torrent rejected because it contains an unsafe file path.");
            e.errorReported = true;
            DownloadStatus &ds = m_downloads[infoHash];
            ds.state = "failed";
            ds.error = e.lastError;
            emit statusChanged(ds);
            emit errorOccurred(infoHash, e.lastError);
            return;
        }
        const int i = static_cast<int>(idx);
        const qint64 sz = fs.file_size(idx);
        const QString fileName = QFileInfo(rel).fileName();
        int score = 0;
        if (isVideoFileName(fileName)) {
            score = 10;
            if (e.desiredEpisode > 0) {
                const auto parsed = SourceAdapter::parseReleaseName(fileName);
                if (parsed.episode == e.desiredEpisode)
                    score = 100;
            }
        }
        if (score > bestScore || (score == bestScore && sz > bestSize)) {
            bestScore = score;
            bestSize = sz;
            bestIndex = i;
            bestRelPath = rel;
        }
    }

    if (bestIndex < 0) {
        bestIndex = 0;
        bestRelPath = sanitizeRelativePath(QString::fromStdString(fs.file_path(lt::file_index_t{0})));
    }

    // Select only the chosen episode file in batch torrents.
    for (lt::file_index_t idx{0}; idx < lt::file_index_t{fs.num_files()}; ++idx) {
        const bool selected = (static_cast<int>(idx) == bestIndex);
        e.handle.file_priority(idx, selected ? lt::default_priority : lt::dont_download);
    }

    const lt::torrent_status st = e.handle.status(lt::torrent_handle::query_save_path);
    const QString saveRoot = QString::fromStdString(st.save_path);
    const QString fullPath = QDir::cleanPath(saveRoot + "/" + bestRelPath);

    e.fileIndex = bestIndex;
    e.fileSize = fs.file_size(lt::file_index_t{bestIndex});
    e.fileConfigured = true;
    if (e.displayName.isEmpty())
        e.displayName = QString::fromStdString(ti->name());

    bool alreadyComplete = st.is_finished || st.is_seeding;
    if (!alreadyComplete && e.fileSize > 0) {
        std::vector<std::int64_t> fp;
        e.handle.file_progress(fp, lt::torrent_handle::piece_granularity);
        if (e.fileIndex < static_cast<int>(fp.size()) && fp[static_cast<std::size_t>(e.fileIndex)] >= e.fileSize)
            alreadyComplete = true;
    }
    if (alreadyComplete)
        e.completed = true;

    DownloadStatus &ds = m_downloads[infoHash];
    ds.filePath = fullPath;
    ds.bytesTotal = e.fileSize;
    ds.name = e.displayName;
    ds.hasMetadata = true;
    if (e.completed) {
        ds.state = "completed";
        ds.progress = 1.0;
        ds.bytesDone = e.fileSize;
    } else if (e.manuallyPaused || e.wifiPaused) {
        ds.state = "paused";
    } else {
        ds.state = "downloading";
    }

    if (!e.completed) {
        if (e.streaming && isInitialBufferReady(infoHash))
            shiftToSequentialStreaming(infoHash);
        else
            prioritiseInitialPieces(infoHash);
    }
    ds.bufferReady = isInitialBufferReady(infoHash);
    ds.bufferProgress = computeBufferProgress(infoHash);
    e.handle.save_resume_data(lt::torrent_handle::save_info_dict);

    emit metadataReady(infoHash, fullPath, e.fileSize);
    emit statusChanged(ds);
}

void TorrentEngine::prioritiseInitialPieces(const QString &infoHash) {
    if (!m_impl->entries.contains(infoHash))
        return;
    const TorrentEntry &e = m_impl->entries[infoHash];
    if (!e.handle.is_valid() || e.fileIndex < 0 || e.fileSize <= 0 || e.completed)
        return;
    std::shared_ptr<const lt::torrent_info> ti = e.handle.torrent_file();
    if (!ti || ti->piece_length() <= 0)
        return;

    const std::vector<lt::piece_index_t> pieces = initialBufferPieces(*ti, e.fileIndex, e.fileSize);
    if (pieces.empty())
        return;

    // Clear stale deadlines on middle pieces and keep sequential order so
    // initial head + tail pieces finish fast without scattering bandwidth.
    e.handle.clear_piece_deadlines();
    e.handle.set_flags(lt::torrent_flags::sequential_download);

    // Order deadlines tightly: head piece 0 at 0ms, last piece at 10ms, any
    // additional head pieces covering min(1 MiB, fileSize) at 20, 30, ...
    const lt::piece_index_t tailPiece = ti->map_file(lt::file_index_t{e.fileIndex}, e.fileSize - 1, 1).piece;
    int nextHeadDeadline = 0;
    for (const lt::piece_index_t p : pieces) {
        if (e.handle.have_piece(p))
            continue;
        e.handle.piece_priority(p, lt::top_priority);
        if (p == tailPiece && p != pieces.front()) {
            e.handle.set_piece_deadline(p, 10);
        } else {
            e.handle.set_piece_deadline(p, nextHeadDeadline);
            nextHeadDeadline = (nextHeadDeadline == 0) ? 20 : (nextHeadDeadline + 10);
        }
    }
}

void TorrentEngine::shiftToSequentialStreaming(const QString &infoHash) {
    if (!m_impl->entries.contains(infoHash))
        return;
    TorrentEntry &e = m_impl->entries[infoHash];
    if (!e.handle.is_valid() || !e.fileConfigured || e.completed)
        return;
    e.streamShifted = true;
    e.handle.set_flags(lt::torrent_flags::sequential_download);
    prioritise(infoHash, e.streamCursorOffset, kStreamAheadBytes);
}

void TorrentEngine::prioritise(const QString &infoHash, qint64 offset, qint64 length) {
    const QString key = infoHash.toUpper();
    if (!m_impl->entries.contains(key))
        return;
    TorrentEntry &e = m_impl->entries[key];
    if (!e.handle.is_valid() || e.fileIndex < 0 || e.fileSize <= 0 || e.completed || offset >= e.fileSize)
        return;
    std::shared_ptr<const lt::torrent_info> ti = e.handle.torrent_file();
    if (!ti || ti->piece_length() <= 0)
        return;

    const qint64 safeOffset = qMax<qint64>(0, offset);
    const qint64 clampedLen = qBound<qint64>(1, length, e.fileSize - safeOffset);
    const int pieceLen = ti->piece_length();
    const bool tailRead = safeOffset >= e.fileSize - static_cast<qint64>(pieceLen) * 2;
    const bool bufferReady = isInitialBufferReady(key);

    // Before the initial buffer finishes, avoid scattering across middle pieces.
    if (!bufferReady && safeOffset > 0 && !tailRead) {
        const lt::peer_request req = ti->map_file(lt::file_index_t{e.fileIndex}, safeOffset, 1);
        const int maxPieces = qMin(2, ti->num_pieces() - static_cast<int>(req.piece));
        for (int i = 0; i < maxPieces; ++i) {
            const lt::piece_index_t p{static_cast<int>(req.piece) + i};
            if (!e.handle.have_piece(p)) {
                e.handle.piece_priority(p, lt::top_priority);
                e.handle.set_piece_deadline(p, i * 20);
            }
        }
        return;
    }

    if (bufferReady && !tailRead)
        e.streamCursorOffset = safeOffset;
    if (bufferReady)
        e.handle.set_flags(lt::torrent_flags::sequential_download);

    const lt::peer_request req = ti->map_file(lt::file_index_t{e.fileIndex}, safeOffset, 1);
    const int neededPieces = static_cast<int>(
        qMax<qint64>(1, (clampedLen + req.start + pieceLen - 1) / pieceLen));
    const int aheadPieces = tailRead ? qMin(2, neededPieces) : qMin(8, qMax(neededPieces, 4));
    for (int i = 0; i < aheadPieces; ++i) {
        const int idx = static_cast<int>(req.piece) + i;
        if (idx >= ti->num_pieces())
            break;
        const lt::piece_index_t p{idx};
        if (e.handle.have_piece(p))
            continue;
        e.handle.piece_priority(p, i < 2 ? lt::top_priority : lt::download_priority_t{6});
        e.handle.set_piece_deadline(p, i * 80);
    }
}

bool TorrentEngine::haveByteRange(const QString &infoHash, qint64 offset, qint64 length) const {
    const QString key = infoHash.toUpper();
    if (!m_impl->entries.contains(key))
        return false;
    const TorrentEntry &e = m_impl->entries[key];
    if (!e.handle.is_valid() || e.fileIndex < 0 || e.fileSize <= 0)
        return false;
    if (e.completed)
        return true;
    std::shared_ptr<const lt::torrent_info> ti = e.handle.torrent_file();
    if (!ti || ti->piece_length() <= 0)
        return false;

    const qint64 safeOffset = qMax<qint64>(0, offset);
    if (safeOffset >= e.fileSize)
        return true;
    const qint64 clampedLen = qBound<qint64>(1, length, e.fileSize - safeOffset);
    const lt::peer_request req = ti->map_file(lt::file_index_t{e.fileIndex}, safeOffset, 1);
    const int pieceLen = ti->piece_length();
    const int count = static_cast<int>(
        qMax<qint64>(1, (clampedLen + req.start + pieceLen - 1) / pieceLen));
    for (int i = 0; i < count; ++i) {
        const int idx = static_cast<int>(req.piece) + i;
        if (idx >= ti->num_pieces())
            break;
        if (!e.handle.have_piece(lt::piece_index_t{idx}))
            return false;
    }
    return true;
}

qreal TorrentEngine::computeBufferProgress(const QString &infoHash) const {
    if (!m_impl->entries.contains(infoHash))
        return 0.0;
    const TorrentEntry &e = m_impl->entries[infoHash];
    if (!e.handle.is_valid() || !e.fileConfigured || e.fileSize <= 0)
        return 0.0;
    if (e.completed || isInitialBufferReady(infoHash))
        return 1.0;

    std::shared_ptr<const lt::torrent_info> ti = e.handle.torrent_file();
    if (!ti)
        return 0.0;
    const std::vector<lt::piece_index_t> pieces = initialBufferPieces(*ti, e.fileIndex, e.fileSize);
    if (pieces.empty())
        return 0.0;

    bool allHave = true;
    for (const lt::piece_index_t p : pieces) {
        if (!e.handle.have_piece(p)) {
            allHave = false;
            break;
        }
    }
    if (allHave)
        return 0.99; // Waiting briefly for file creation/flush on disk.

    std::vector<lt::partial_piece_info> queue;
    e.handle.get_download_queue(queue);
    QHash<int, qreal> partial;
    for (const lt::partial_piece_info &info : queue) {
        if (info.blocks_in_piece > 0)
            partial.insert(static_cast<int>(info.piece_index),
                           qBound<qreal>(0.0, qreal(info.finished) / info.blocks_in_piece, 0.99));
    }

    qreal total = 0.0;
    for (const lt::piece_index_t p : pieces) {
        if (e.handle.have_piece(p))
            total += 1.0;
        else
            total += partial.value(static_cast<int>(p), 0.0);
    }
    return qBound<qreal>(0.0, total / static_cast<qreal>(pieces.size()), 0.99);
}

qreal TorrentEngine::bufferProgress(const QString &infoHash) const {
    return computeBufferProgress(infoHash.toUpper());
}

bool TorrentEngine::isFileComplete(const QString &infoHash) const {
    const QString key = infoHash.toUpper();
    if (!m_impl->entries.contains(key))
        return false;
    return m_impl->entries[key].completed;
}

bool TorrentEngine::isInitialBufferReady(const QString &infoHash) const {
    const QString key = infoHash.toUpper();
    if (!m_impl->entries.contains(key))
        return false;
    const TorrentEntry &e = m_impl->entries[key];
    if (!e.handle.is_valid() || !e.fileConfigured || e.fileSize <= 0)
        return false;
    if (e.completed)
        return true;
    const QString path = m_downloads.value(key).filePath;
    if (path.isEmpty() || !QFileInfo::exists(path))
        return false;

    std::shared_ptr<const lt::torrent_info> ti = e.handle.torrent_file();
    if (!ti)
        return false;
    const std::vector<lt::piece_index_t> pieces = initialBufferPieces(*ti, e.fileIndex, e.fileSize);
    if (pieces.empty())
        return false;
    for (const lt::piece_index_t p : pieces) {
        if (!e.handle.have_piece(p))
            return false;
    }
    return true;
}

void TorrentEngine::processAlerts() {
    if (!m_impl || !m_impl->session)
        return;
    std::vector<lt::alert *> alerts;
    m_impl->session->pop_alerts(&alerts);

    auto failTorrent = [&](const QString &hash, const QString &message) {
        if (m_impl->removedHashes.contains(hash) || !m_impl->entries.contains(hash))
            return;
        TorrentEntry &e = m_impl->entries[hash];
        e.lastError = message;
        e.errorReported = true;
        if (m_downloads.contains(hash)) {
            m_downloads[hash].state = "failed";
            m_downloads[hash].error = e.lastError;
            emit statusChanged(m_downloads[hash]);
        }
        emit errorOccurred(hash, e.lastError);
    };

    QSet<QString> pieceHashes;
    for (lt::alert *a : alerts) {
        if (auto *mr = lt::alert_cast<lt::metadata_received_alert>(a)) {
            configureSelectedFile(hashToHex(mr->handle.info_hashes()));
        } else if (auto *mf = lt::alert_cast<lt::metadata_failed_alert>(a)) {
            const QString hash = hashToHex(mf->handle.info_hashes());
            qWarning() << "TorrentEngine: metadata failed for" << hash << mf->message().c_str();
        } else if (auto *pf = lt::alert_cast<lt::piece_finished_alert>(a)) {
            const QString hash = hashToHex(pf->handle.info_hashes());
            if (!m_impl->removedHashes.contains(hash) && m_impl->entries.contains(hash)) {
                pieceHashes.insert(hash);
                TorrentEntry &e = m_impl->entries[hash];
                if (e.streaming && !e.streamShifted && isInitialBufferReady(hash))
                    shiftToSequentialStreaming(hash);
            }
        } else if (auto *tf = lt::alert_cast<lt::torrent_finished_alert>(a)) {
            const QString hash = hashToHex(tf->handle.info_hashes());
            if (!m_impl->removedHashes.contains(hash) && m_impl->entries.contains(hash)) {
                TorrentEntry &e = m_impl->entries[hash];
                if (!e.completed) {
                    e.completed = true;
                    if (!m_seedAfterComplete && e.handle.is_valid()) {
                        e.handle.unset_flags(lt::torrent_flags::auto_managed);
                        e.handle.pause();
                    }
                    if (e.handle.is_valid())
                        e.handle.save_resume_data(lt::torrent_handle::save_info_dict);
                }
                pieceHashes.insert(hash);
            }
        } else if (auto *rd = lt::alert_cast<lt::save_resume_data_alert>(a)) {
            const QString hash = hashToHex(rd->handle.info_hashes());
            if (!m_impl->removedHashes.contains(hash) && m_impl->entries.contains(hash)) {
                const auto buf = lt::write_resume_data_buf(rd->params);
                writeResumeFile(hash, QByteArray(buf.data(), static_cast<qsizetype>(buf.size())));
            }
        } else if (auto *rdf = lt::alert_cast<lt::save_resume_data_failed_alert>(a)) {
            if (rdf->error != lt::errors::resume_data_not_modified
                && rdf->error != lt::errors::no_metadata) {
                qWarning() << "TorrentEngine: save_resume_data failed:" << rdf->message().c_str();
            }
        } else if (auto *fe = lt::alert_cast<lt::file_error_alert>(a)) {
            failTorrent(hashToHex(fe->handle.info_hashes()),
                        tr("File error: %1").arg(QString::fromStdString(fe->message())));
        } else if (auto *te = lt::alert_cast<lt::torrent_error_alert>(a)) {
            failTorrent(hashToHex(te->handle.info_hashes()),
                        QString::fromStdString(te->message()));
        } else if (auto *tre = lt::alert_cast<lt::tracker_error_alert>(a)) {
            const std::string msg = tre->message();
            // Skip noisy unreachable interface messages (loopback, link-local, inactive VPN).
            if (msg.find("skipping tracker announce (unreachable)") != std::string::npos
                || msg.find("[127.0.0.1:") != std::string::npos
                || msg.find("[[::1]:") != std::string::npos
                || msg.find("[[fe80::") != std::string::npos) {
                continue;
            }
            qWarning() << "TorrentEngine: tracker error" << hashToHex(tre->handle.info_hashes())
                       << msg.c_str();
        }
    }

    for (const QString &hash : pieceHashes)
        emit pieceAvailable(hash);
}

void TorrentEngine::pollUpdates() {
    processAlerts();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    std::vector<std::int64_t> fileProgressBuf;

    for (auto it = m_impl->entries.begin(); it != m_impl->entries.end(); ++it) {
        const QString &hash = it.key();
        TorrentEntry &e = it.value();
        if (!e.handle.is_valid())
            continue;

        const auto dlIt = m_downloads.constFind(hash);
        const bool hadPrevious = (dlIt != m_downloads.constEnd());
        const DownloadStatus prev = hadPrevious ? dlIt.value() : DownloadStatus{};
        const bool needName = prev.name.isEmpty() && e.displayName.isEmpty();
        const lt::torrent_status st = e.handle.status(
            needName ? lt::torrent_handle::query_name : lt::status_flags_t{});
        if (st.has_metadata && !e.fileConfigured)
            configureSelectedFile(hash);

        DownloadStatus ds = hadPrevious ? m_downloads.value(hash) : DownloadStatus{};
        ds.infoHash = hash;
        ds.hasMetadata = st.has_metadata;
        ds.peers = st.num_peers;
        ds.seeders = st.num_seeds;
        ds.downloadRate = (e.manuallyPaused || e.wifiPaused || e.completed)
                              ? 0.0
                              : static_cast<qreal>(st.download_payload_rate);
        ds.uploadRate = (e.manuallyPaused || e.wifiPaused)
                            ? 0.0
                            : static_cast<qreal>(st.upload_payload_rate);
        if (ds.name.isEmpty())
            ds.name = !e.displayName.isEmpty() ? e.displayName : QString::fromStdString(st.name);

        if (st.errc && !e.errorReported) {
            e.lastError = QString::fromStdString(st.errc.message());
            e.errorReported = true;
            emit errorOccurred(hash, e.lastError);
        }

        if (e.fileConfigured && e.fileSize > 0) {
            fileProgressBuf.clear();
            e.handle.file_progress(fileProgressBuf, lt::torrent_handle::piece_granularity);
            if (e.fileIndex >= 0 && e.fileIndex < static_cast<int>(fileProgressBuf.size()))
                ds.bytesDone = fileProgressBuf[static_cast<std::size_t>(e.fileIndex)];
            else
                ds.bytesDone = st.total_wanted_done;
            ds.bytesTotal = e.fileSize;
            ds.progress = qBound<qreal>(0.0, qreal(ds.bytesDone) / e.fileSize, 1.0);
            if (ds.bytesDone >= e.fileSize && !e.completed) {
                e.completed = true;
                if (!m_seedAfterComplete) {
                    e.handle.unset_flags(lt::torrent_flags::auto_managed);
                    e.handle.pause();
                }
                e.handle.save_resume_data(lt::torrent_handle::save_info_dict);
                emit pieceAvailable(hash);
            }
        } else {
            ds.bytesDone = st.total_wanted_done;
            ds.bytesTotal = st.total_wanted;
            ds.progress = st.progress;
        }

        if (ds.bytesDone > e.lastBytesDone) {
            e.lastBytesDone = ds.bytesDone;
            e.lastProgressMs = now;
        }

        ds.error = e.lastError;
        if (st.errc || (!e.lastError.isEmpty() && e.errorReported))
            ds.state = "failed";
        else if (e.completed || st.is_seeding || st.is_finished)
            ds.state = "completed";
        else if (e.manuallyPaused || e.wifiPaused)
            ds.state = "paused";
        else if (!st.has_metadata)
            ds.state = "fetching_metadata";
        else if (ds.downloadRate < 1024.0 && now - e.lastProgressMs > kStallTimeoutMs)
            ds.state = "stalled";
        else
            ds.state = "downloading";

        if (ds.state == "stalled" && !e.manuallyPaused && !e.wifiPaused
            && now - e.lastReannounceMs >= kStallReannounceMs) {
            e.lastReannounceMs = now;
            e.handle.force_reannounce();
            e.handle.force_dht_announce();
        }

        ds.bufferReady = isInitialBufferReady(hash);
        ds.bufferProgress = ds.bufferReady ? 1.0 : computeBufferProgress(hash);
        if (e.streaming && !e.streamShifted && ds.bufferReady) {
            shiftToSequentialStreaming(hash);
            emit pieceAvailable(hash);
        }

        const bool idleState = (ds.state == "paused" || ds.state == "completed");
        const bool changed = !hadPrevious || statusMeaningfullyChanged(prev, ds);
        m_downloads.insert(hash, ds);
        if (changed && (!idleState || !hadPrevious || prev.state != ds.state || prev.bytesDone != ds.bytesDone
                        || prev.error != ds.error || prev.bufferReady != ds.bufferReady
                        || (m_seedAfterComplete && ds.state == "completed"
                            && (qAbs(prev.uploadRate - ds.uploadRate) >= 1024.0 || prev.peers != ds.peers)))) {
            emit statusChanged(ds);
        }

        if (st.has_metadata && !e.completed && now - e.lastResumeSaveMs >= kResumeIntervalMs) {
            e.lastResumeSaveMs = now;
            e.handle.save_resume_data(
                lt::torrent_handle::save_info_dict | lt::torrent_handle::only_if_modified);
        }
    }
    updatePollInterval();
}

#else

TorrentEngine::TorrentEngine(QObject *parent) : QObject(parent) {
    m_available = false;
    m_unavailableReason = tr("Built-in BitTorrent downloads need libtorrent-rasterbar, which is not installed. You can copy or open magnet links in an external client.");
}

TorrentEngine::~TorrentEngine() = default;
void TorrentEngine::configure(const QString &, const QString &) {}
void TorrentEngine::setSeedAfterComplete(bool seed) { m_seedAfterComplete = seed; }
void TorrentEngine::setWifiPaused(bool paused) { m_wifiPaused = paused; }
void TorrentEngine::loadResumeFiles() {}
void TorrentEngine::add(const QString &magnetLink, int, const QString &) {
    emit errorOccurred(extractInfoHash(magnetLink), m_unavailableReason);
}
void TorrentEngine::pause(const QString &) {}
void TorrentEngine::resume(const QString &) {}
void TorrentEngine::remove(const QString &infoHash, bool) { m_downloads.remove(infoHash.toUpper()); }
void TorrentEngine::reprioritiseForStream(const QString &) {}
void TorrentEngine::prioritise(const QString &, qint64, qint64) {}
bool TorrentEngine::haveByteRange(const QString &, qint64, qint64) const { return false; }
qreal TorrentEngine::bufferProgress(const QString &) const { return 0.0; }
bool TorrentEngine::isInitialBufferReady(const QString &) const { return false; }
bool TorrentEngine::isFileComplete(const QString &) const { return false; }

#endif

TorrentEngine::DownloadStatus TorrentEngine::status(const QString &infoHash) const {
    return m_downloads.value(infoHash.toUpper());
}

QVariantList TorrentEngine::allStatuses() const {
    QVariantList out;
    for (auto it = m_downloads.begin(); it != m_downloads.end(); ++it) {
        out << QVariantMap{
            {"infoHash", it.value().infoHash},
            {"name", it.value().name},
            {"filePath", it.value().filePath},
            {"state", it.value().state},
            {"progress", it.value().progress},
            {"bufferProgress", it.value().bufferProgress},
            {"bytesDone", static_cast<qreal>(it.value().bytesDone)},
            {"bytesTotal", static_cast<qreal>(it.value().bytesTotal)},
            {"peers", it.value().peers},
            {"seeders", it.value().seeders},
            {"downloadRate", it.value().downloadRate},
            {"uploadRate", it.value().uploadRate},
            {"bufferReady", it.value().bufferReady},
            {"error", it.value().error},
        };
    }
    return out;
}
