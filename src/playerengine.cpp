// Player engine — embedded libmpv control, events, tracks & audio state.
#include "playerengine.h"

#include "mpvitem.h"

#include <QDateTime>
#include <QDebug>
#include <QFileInfo>
#include <QMetaObject>
#include <QThread>
#include <QVariantMap>

#ifdef HAVE_LIBMPV
#include <mpv/client.h>

namespace {

constexpr qint64 kPositionEmitIntervalMs = 250;
constexpr qint64 kPositionJumpThresholdMs = 1500;
constexpr qint64 kDurationNoiseMs = 250;
constexpr int kMaxErrorLogChars = 8192;
constexpr uint64_t kPropTimePos = 1;
constexpr uint64_t kPropDuration = 2;
constexpr uint64_t kPropPause = 3;
constexpr uint64_t kPropPausedForCache = 4;
constexpr uint64_t kPropCacheBuffering = 5;
constexpr uint64_t kPropVolume = 6;
constexpr uint64_t kPropMute = 7;
constexpr uint64_t kPropTrackList = 8;

void onMpvWakeup(void *ctx) {
    auto *bridge = static_cast<PlayerEngine::WakeupBridge *>(ctx);
    if (!bridge)
        return;
    QPointer<PlayerEngine> engine;
    {
        QMutexLocker lock(&bridge->mutex);
        engine = bridge->engine;
    }
    if (!engine)
        return;
    QMetaObject::invokeMethod(engine.data(), "drainEvents", Qt::QueuedConnection);
}

QString nodeString(const mpv_node &node) {
    if (node.format == MPV_FORMAT_STRING && node.u.string)
        return QString::fromUtf8(node.u.string);
    return {};
}

int64_t nodeInt(const mpv_node &node, int64_t fallback = 0) {
    if (node.format == MPV_FORMAT_INT64)
        return node.u.int64;
    if (node.format == MPV_FORMAT_DOUBLE)
        return static_cast<int64_t>(node.u.double_);
    return fallback;
}

bool nodeBool(const mpv_node &node) {
    if (node.format == MPV_FORMAT_FLAG)
        return node.u.flag != 0;
    return false;
}

} // namespace

PlayerEngine::MpvHandleBox::~MpvHandleBox() {
    if (handle) {
        mpv_set_wakeup_callback(handle, nullptr, nullptr);
        mpv_terminate_destroy(handle);
        handle = nullptr;
    }
}

#endif

PlayerEngine::PlayerEngine(QObject *parent) : QObject(parent) {
#ifdef HAVE_LIBMPV
    m_available = true;
#else
    m_available = false;
#endif
}

PlayerEngine::~PlayerEngine() {
    m_stopping = true;
    m_pendingLoad = {};
#ifdef HAVE_LIBMPV
    if (m_box && m_box->wakeup) {
        QMutexLocker lock(&m_box->wakeup->mutex);
        m_box->wakeup->engine = nullptr;
    }
    if (m_box && m_box->handle)
        mpv_set_wakeup_callback(m_box->handle, nullptr, nullptr);
    // Dropping m_box terminates mpv only after any MpvRenderer releases its
    // own shared_ptr following mpv_render_context_free().
    m_box.reset();
#endif
}

void PlayerEngine::setPosition(qint64 pos, bool forceEmit) {
    const qint64 clamped = qMax<qint64>(0, pos);
    const bool valueChanged = (m_positionMs != clamped);
    m_positionMs = clamped;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool jump = (m_lastEmittedPositionMs < 0)
                      || (qAbs(clamped - m_lastEmittedPositionMs) > kPositionJumpThresholdMs);
    const bool intervalElapsed = (m_lastPositionEmitMs < 0)
                                 || (now - m_lastPositionEmitMs >= kPositionEmitIntervalMs);
    if (!forceEmit && !jump && (!valueChanged || !intervalElapsed))
        return;

    m_lastPositionEmitMs = now;
    m_lastEmittedPositionMs = clamped;
    emit positionChanged(clamped);
}

void PlayerEngine::setDuration(qint64 dur, bool forceEmit) {
    const qint64 clamped = qMax<qint64>(0, dur);
    if (m_durationMs == clamped)
        return;
    if (!forceEmit && m_durationMs > 0 && clamped > 0 && qAbs(clamped - m_durationMs) < kDurationNoiseMs)
        return;
    m_durationMs = clamped;
    emit durationChanged(clamped);
}

void PlayerEngine::setPlaying(bool playing) {
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
}

void PlayerEngine::setPaused(bool paused) {
    if (m_paused == paused)
        return;
    m_paused = paused;
    emit pausedChanged();
    setPosition(m_positionMs, true);
    updateBufferingState();
}

void PlayerEngine::setBuffering(bool buffering) {
    if (m_buffering == buffering)
        return;
    m_buffering = buffering;
    emit bufferingChanged(buffering);
}

void PlayerEngine::updateBufferingState() {
    const bool activeCacheFill = m_playing && !m_paused
                                 && m_cacheBufferingState >= 0
                                 && m_cacheBufferingState < 100;
    setBuffering(m_playing && (m_pausedForCache || activeCacheFill));
}

void PlayerEngine::setError(const QString &error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorOccurred(error);
}

void PlayerEngine::clearTracks() {
    if (m_audioTracks.isEmpty() && m_subtitleTracks.isEmpty())
        return;
    m_audioTracks.clear();
    m_subtitleTracks.clear();
    emit tracksChanged();
}

void PlayerEngine::attachMpvItem(MpvItem *item) {
    if (m_attachedItem == item)
        return;
    if (m_attachedItem)
        m_attachedItem->setPlayerEngine(nullptr);
    m_attachedItem = item;
    m_rendererReady = false;
    if (m_attachedItem)
        m_attachedItem->setPlayerEngine(this);
}

void PlayerEngine::detachMpvItem(MpvItem *item) {
    if (m_attachedItem != item)
        return;
    m_attachedItem = nullptr;
    m_rendererReady = false;
}

void PlayerEngine::markRendererReady() {
    m_rendererReady = true;
    if (m_pendingLoad.valid) {
        const PendingLoad load = m_pendingLoad;
        m_pendingLoad = {};
        startLoad(load);
    }
}

#ifdef HAVE_LIBMPV

bool PlayerEngine::ensureInitialized() {
    if (m_box && m_box->handle)
        return true;

    mpv_handle *mpv = mpv_create();
    if (!mpv) {
        setError(tr("Could not initialize built-in video player."));
        return false;
    }

    mpv_set_option_string(mpv, "vo", "libmpv");
    mpv_set_option_string(mpv, "config", "no");
    mpv_set_option_string(mpv, "load-scripts", "no");
    mpv_set_option_string(mpv, "osc", "no");
    mpv_set_option_string(mpv, "input-default-bindings", "no");
    mpv_set_option_string(mpv, "input-vo-keyboard", "no");
    mpv_set_option_string(mpv, "video-sync", "audio");
    // Avoid noisy CUDA probe errors & startup delay on systems without an NVIDIA GPU.
    const bool hasNvidia = QFileInfo::exists(QStringLiteral("/dev/nvidia0"));
    mpv_set_option_string(mpv, "hwdec", hasNvidia ? "auto-safe" : "vaapi-copy,vaapi,no");
    const int lavcThreads = qBound(1, QThread::idealThreadCount() / 2, 4);
    mpv_set_option_string(mpv, "vd-lavc-threads", QByteArray::number(lavcThreads).constData());
    mpv_set_option_string(mpv, "keep-open", "no");
    mpv_set_option_string(mpv, "cache", "yes");
    mpv_set_option_string(mpv, "cache-secs", "12");
    mpv_set_option_string(mpv, "demuxer-readahead-secs", "20");
    mpv_set_option_string(mpv, "demuxer-max-bytes", "24MiB");
    mpv_set_option_string(mpv, "demuxer-max-back-bytes", "8MiB");
    mpv_set_option_string(mpv, "demuxer-donate-buffer", "yes");
    mpv_set_option_string(mpv, "hr-seek", "no");
    mpv_set_option_string(mpv, "hr-seek-framedrop", "yes");
    mpv_set_option_string(mpv, "audio-buffer", "0.2");
    mpv_set_option_string(mpv, "audio-pitch-correction", "yes");
    mpv_set_option_string(mpv, "volume-max", "100");
    mpv_set_option_string(mpv, "sub-auto", "no");
    mpv_set_option_string(mpv, "ytdl", "no");
    mpv_set_option_string(mpv, "stream-lavf-o", "reconnect=1,reconnect_streamed=1,reconnect_delay_max=5");
    mpv_set_option_string(mpv, "msg-level", "all=error");
    mpv_set_option_string(mpv, "terminal", "no");
    mpv_set_option_string(mpv, "audio-display", "no");
    mpv_set_option_string(mpv, "volume", QByteArray::number(m_volume).constData());
    mpv_set_option_string(mpv, "mute", m_muted ? "yes" : "no");

    const int initErr = mpv_initialize(mpv);
    if (initErr < 0) {
        qWarning() << "PlayerEngine: mpv_initialize failed:" << mpv_error_string(initErr);
        mpv_terminate_destroy(mpv);
        setError(tr("Could not initialize built-in video player."));
        return false;
    }

    mpv_request_log_messages(mpv, "error");
    mpv_observe_property(mpv, kPropTimePos, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, kPropDuration, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, kPropPause, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, kPropPausedForCache, "paused-for-cache", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, kPropCacheBuffering, "cache-buffering-state", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, kPropVolume, "volume", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, kPropMute, "mute", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, kPropTrackList, "track-list", MPV_FORMAT_NODE);

    auto box = std::make_shared<MpvHandleBox>();
    box->handle = mpv;
    box->wakeup = std::make_shared<WakeupBridge>();
    box->wakeup->engine = this;
    m_box = std::move(box);

    mpv_set_wakeup_callback(m_box->handle, onMpvWakeup, m_box->wakeup.get());
    return true;
}

void PlayerEngine::play(const QString &url, qint64 startPositionMs,
                        const QString &title, const QString &subtitleLang) {
    if (url.trimmed().isEmpty()) {
        setError(tr("Playback failed."));
        setPlaying(false);
        setPaused(false);
        return;
    }
    if (!ensureInitialized()) {
        setPlaying(false);
        setPaused(false);
        return;
    }

    PendingLoad load;
    load.valid = true;
    load.url = url;
    load.startPositionMs = qMax<qint64>(0, startPositionMs);
    load.title = title;
    load.subtitleLang = subtitleLang;

    m_stopping = false;
    m_playbackFailed = false;
    m_pausedForCache = false;
    m_cacheBufferingState = -1;
    m_positionMs = load.startPositionMs;
    m_lastPositionEmitMs = QDateTime::currentMSecsSinceEpoch();
    m_lastEmittedPositionMs = m_positionMs;
    m_durationMs = 0;
    m_lastErrorLog.clear();
    clearTracks();
    setError(QString());
    setBuffering(false);
    setPaused(false);
    emit positionChanged(m_positionMs);
    emit durationChanged(m_durationMs);

    // Mark playing immediately so QML's lazy MpvItem Loader instantiates and
    // attaches its OpenGL renderer before the load executes.
    setPlaying(true);

    if (!m_rendererReady) {
        m_pendingLoad = load;
        if (m_attachedItem)
            m_attachedItem->update();
        return;
    }

    startLoad(load);
}

void PlayerEngine::startLoad(const PendingLoad &load) {
    if (!ensureInitialized() || !m_box || !m_box->handle)
        return;

    m_switchingFile = true;
    m_playbackFailed = false;

    const QByteArray titleBytes = load.title.toUtf8();
    mpv_set_property_string(m_box->handle, "force-media-title", titleBytes.constData());

    const QByteArray slangBytes = load.subtitleLang.toUtf8();
    mpv_set_property_string(m_box->handle, "slang", slangBytes.constData());

    const QByteArray startBytes = load.startPositionMs > 0
                                      ? QByteArray::number(load.startPositionMs / 1000.0, 'f', 1)
                                      : QByteArrayLiteral("none");
    mpv_set_property_string(m_box->handle, "start", startBytes.constData());

    const QByteArray urlBytes = load.url.toUtf8();
    const char *cmd[] = {"loadfile", urlBytes.constData(), "replace", nullptr};
    const int err = mpv_command_async(m_box->handle, 0, cmd);
    if (err < 0) {
        m_switchingFile = false;
        m_playbackFailed = true;
        setError(tr("Playback failed: %1").arg(QString::fromUtf8(mpv_error_string(err))));
        setBuffering(false);
        setPlaying(false);
        setPaused(false);
    }
}

void PlayerEngine::pause() {
    if (m_box && m_box->handle) {
        int flag = 1;
        mpv_set_property_async(m_box->handle, 0, "pause", MPV_FORMAT_FLAG, &flag);
    }
    setPaused(true);
}

void PlayerEngine::resume() {
    if (m_box && m_box->handle) {
        int flag = 0;
        mpv_set_property_async(m_box->handle, 0, "pause", MPV_FORMAT_FLAG, &flag);
    }
    setPaused(false);
}

void PlayerEngine::stop() {
    m_pendingLoad = {};
    m_stopping = true;
    m_switchingFile = false;
    m_playbackFailed = false;
    m_pausedForCache = false;
    m_cacheBufferingState = -1;
    if (m_box && m_box->handle) {
        const char *cmd[] = {"stop", nullptr};
        mpv_command_async(m_box->handle, 0, cmd);
    }
    // Keep the final playback position intact across stop() so Backend::saveProgress()
    // can flush the user's real progress before UI state clears.
    const bool hadDuration = (m_durationMs != 0);
    m_lastErrorLog.clear();
    m_lastErrorLog.squeeze();
    clearTracks();
    setBuffering(false);
    setPlaying(false);
    setPaused(false);
    if (hadDuration) {
        m_durationMs = 0;
        emit durationChanged(0);
    }
}

void PlayerEngine::seek(qint64 positionMs) {
    qint64 clamped = qMax<qint64>(0, positionMs);
    if (m_durationMs > 0)
        clamped = qMin(clamped, m_durationMs);
    if (m_box && m_box->handle) {
        const QByteArray sec = QByteArray::number(clamped / 1000.0, 'f', 3);
        const char *cmd[] = {"seek", sec.constData(), "absolute", nullptr};
        mpv_command_async(m_box->handle, 0, cmd);
    }
    setPosition(clamped, true);
}

void PlayerEngine::seekRelative(qint64 deltaMs) {
    if (m_box && m_box->handle) {
        const QByteArray sec = QByteArray::number(deltaMs / 1000.0, 'f', 3);
        const char *cmd[] = {"seek", sec.constData(), "relative", nullptr};
        mpv_command_async(m_box->handle, 0, cmd);
    }
    qint64 next = qMax<qint64>(0, m_positionMs + deltaMs);
    if (m_durationMs > 0)
        next = qMin(next, m_durationMs);
    setPosition(next, true);
}

void PlayerEngine::setVolume(int volume) {
    const int clamped = qBound(0, volume, 100);
    if (m_volume != clamped) {
        m_volume = clamped;
        emit volumeChanged();
    }
    if (m_box && m_box->handle) {
        double v = static_cast<double>(clamped);
        mpv_set_property_async(m_box->handle, 0, "volume", MPV_FORMAT_DOUBLE, &v);
    }
}

void PlayerEngine::setMuted(bool muted) {
    if (m_muted != muted) {
        m_muted = muted;
        emit mutedChanged();
    }
    if (m_box && m_box->handle) {
        int flag = muted ? 1 : 0;
        mpv_set_property_async(m_box->handle, 0, "mute", MPV_FORMAT_FLAG, &flag);
    }
}

void PlayerEngine::setAudioTrack(int id) {
    if (!m_box || !m_box->handle)
        return;
    const QByteArray value = id <= 0 ? QByteArrayLiteral("no") : QByteArray::number(id);
    mpv_set_property_string(m_box->handle, "aid", value.constData());
}

void PlayerEngine::setSubtitleTrack(int id) {
    if (!m_box || !m_box->handle)
        return;
    const QByteArray value = id <= 0 ? QByteArrayLiteral("no") : QByteArray::number(id);
    mpv_set_property_string(m_box->handle, "sid", value.constData());
}

void PlayerEngine::setSubtitleMarginY(int marginPx) {
    if (!m_box || !m_box->handle)
        return;
    const int clamped = qBound(0, marginPx, 240);
    const QByteArray value = QByteArray::number(clamped);
    mpv_set_property_string(m_box->handle, "sub-margin-y", value.constData());
}

void PlayerEngine::refreshTracksFromNode(const void *nodePtr) {
    const auto *node = static_cast<const mpv_node *>(nodePtr);
    if (!node || node->format != MPV_FORMAT_NODE_ARRAY || !node->u.list)
        return;

    QVariantList audio;
    QVariantList subs;
    bool anySubSelected = false;

    const mpv_node_list *arr = node->u.list;
    for (int i = 0; i < arr->num; ++i) {
        const mpv_node &entry = arr->values[i];
        if (entry.format != MPV_FORMAT_NODE_MAP || !entry.u.list)
            continue;

        QString type;
        QString title;
        QString lang;
        int id = 0;
        bool selected = false;

        const mpv_node_list *map = entry.u.list;
        for (int j = 0; j < map->num; ++j) {
            const QString key = QString::fromUtf8(map->keys[j]);
            const mpv_node &val = map->values[j];
            if (key == "type")
                type = nodeString(val);
            else if (key == "title")
                title = nodeString(val);
            else if (key == "lang")
                lang = nodeString(val);
            else if (key == "id")
                id = static_cast<int>(nodeInt(val));
            else if (key == "selected")
                selected = nodeBool(val);
        }

        if (id <= 0 || (type != "audio" && type != "sub"))
            continue;

        QString label;
        if (!title.isEmpty() && !lang.isEmpty())
            label = QString("%1 (%2)").arg(title, lang);
        else if (!title.isEmpty())
            label = title;
        else if (!lang.isEmpty())
            label = lang;
        else
            label = tr("Track %1").arg(id);

        const QVariantMap row{
            {"id", id},
            {"label", label},
            {"lang", lang},
            {"selected", selected},
        };
        if (type == "audio") {
            audio << row;
        } else {
            if (selected)
                anySubSelected = true;
            subs << row;
        }
    }

    subs.prepend(QVariantMap{
        {"id", 0},
        {"label", tr("Off")},
        {"lang", QString()},
        {"selected", !anySubSelected},
    });

    if (m_audioTracks != audio || m_subtitleTracks != subs) {
        m_audioTracks = std::move(audio);
        m_subtitleTracks = std::move(subs);
        emit tracksChanged();
    }
}

void PlayerEngine::drainEvents() {
    if (!m_box || !m_box->handle)
        return;

    while (true) {
        mpv_event *event = mpv_wait_event(m_box->handle, 0);
        if (!event || event->event_id == MPV_EVENT_NONE)
            break;

        switch (event->event_id) {
        case MPV_EVENT_START_FILE:
            m_switchingFile = false;
            m_playbackFailed = false;
            m_lastErrorLog.clear();
            break;

        case MPV_EVENT_FILE_LOADED: {
            mpv_node trackNode{};
            if (mpv_get_property(m_box->handle, "track-list", MPV_FORMAT_NODE, &trackNode) >= 0) {
                refreshTracksFromNode(&trackNode);
                mpv_free_node_contents(&trackNode);
            }
            setPosition(m_positionMs, true);
            if (m_durationMs > 0)
                setDuration(m_durationMs, true);
            break;
        }

        case MPV_EVENT_PROPERTY_CHANGE: {
            auto *prop = static_cast<mpv_event_property *>(event->data);
            if (!prop)
                break;
            switch (event->reply_userdata) {
            case kPropTimePos:
                if (prop->format == MPV_FORMAT_DOUBLE && prop->data)
                    setPosition(static_cast<qint64>(*static_cast<double *>(prop->data) * 1000.0));
                break;
            case kPropDuration:
                if (prop->format == MPV_FORMAT_DOUBLE && prop->data)
                    setDuration(static_cast<qint64>(*static_cast<double *>(prop->data) * 1000.0));
                break;
            case kPropPause:
                if (prop->format == MPV_FORMAT_FLAG && prop->data)
                    setPaused(*static_cast<int *>(prop->data) != 0);
                break;
            case kPropPausedForCache:
                m_pausedForCache = (prop->format == MPV_FORMAT_FLAG && prop->data)
                                       ? (*static_cast<int *>(prop->data) != 0)
                                       : false;
                updateBufferingState();
                break;
            case kPropCacheBuffering: {
                const int next = (prop->format == MPV_FORMAT_DOUBLE && prop->data)
                                     ? static_cast<int>(*static_cast<double *>(prop->data))
                                     : -1;
                if (next == m_cacheBufferingState)
                    break;
                const bool wasComplete = (m_cacheBufferingState < 0 || m_cacheBufferingState >= 100);
                const bool nowComplete = (next < 0 || next >= 100);
                m_cacheBufferingState = next;
                if (wasComplete != nowComplete)
                    updateBufferingState();
                break;
            }
            case kPropVolume:
                if (prop->format == MPV_FORMAT_DOUBLE && prop->data) {
                    const int v = qBound(0, qRound(*static_cast<double *>(prop->data)), 100);
                    if (m_volume != v) {
                        m_volume = v;
                        emit volumeChanged();
                    }
                }
                break;
            case kPropMute:
                if (prop->format == MPV_FORMAT_FLAG && prop->data) {
                    const bool m = (*static_cast<int *>(prop->data) != 0);
                    if (m_muted != m) {
                        m_muted = m;
                        emit mutedChanged();
                    }
                }
                break;
            case kPropTrackList:
                if (prop->format == MPV_FORMAT_NODE && prop->data)
                    refreshTracksFromNode(prop->data);
                break;
            default:
                break;
            }
            break;
        }

        case MPV_EVENT_LOG_MESSAGE: {
            auto *msg = static_cast<mpv_event_log_message *>(event->data);
            if (!msg || !msg->text)
                break;
            if (msg->log_level <= MPV_LOG_LEVEL_ERROR && !m_stopping) {
                const QString text = QString::fromUtf8(msg->text).trimmed();
                if (!text.isEmpty()) {
                    // hwdec probes (e.g. CUDA) log non-fatal ERROR messages while
                    // playback succeeds; only surface fatal errors immediately.
                    const bool benignProbe = msg->log_level > MPV_LOG_LEVEL_FATAL
                        && (text.startsWith(QStringLiteral("CUDA:")) || text.contains(QStringLiteral("libcuda.so")));
                    if (!benignProbe)
                        qWarning() << "PlayerEngine:" << text;
                    if (msg->log_level <= MPV_LOG_LEVEL_FATAL)
                        setError(text);
                    else if (!benignProbe)
                        m_lastErrorLog = text.left(kMaxErrorLogChars);
                }
            }
            break;
        }

        case MPV_EVENT_END_FILE: {
            auto *ef = static_cast<mpv_event_end_file *>(event->data);
            if (!ef)
                break;
            const bool intentional = m_stopping;
            const bool switching = m_switchingFile;
            const bool priorFailed = m_playbackFailed;
            m_stopping = false;

            auto resetPlaybackState = [this] {
                setPosition(m_positionMs, true);
                clearTracks();
                setBuffering(false);
                setPlaying(false);
                setPaused(false);
            };

            if (ef->reason == MPV_END_FILE_REASON_ERROR) {
                m_switchingFile = false;
                m_playbackFailed = true;
                QString detail = QString::fromUtf8(mpv_error_string(ef->error)).trimmed();
                if (detail.isEmpty())
                    detail = m_lastErrorLog;
                setError(detail.isEmpty()
                             ? tr("Playback failed.")
                             : tr("Playback failed: %1").arg(detail));
                resetPlaybackState();
            } else if (ef->reason == MPV_END_FILE_REASON_EOF) {
                // Only natural EOF marks an episode finished.
                m_switchingFile = false;
                m_playbackFailed = false;
                resetPlaybackState();
                if (!intentional && !switching && !priorFailed)
                    emit playbackFinished();
            } else if (!switching) {
                // stop / quit / redirect never mark unwatched episodes watched.
                resetPlaybackState();
            }
            break;
        }

        default:
            break;
        }
    }
}

#else

bool PlayerEngine::ensureInitialized() {
    setError(tr("Built-in playback needs libmpv, which is not installed."));
    return false;
}

void PlayerEngine::play(const QString &, qint64, const QString &, const QString &) {
    setError(tr("Built-in playback needs libmpv, which is not installed."));
    setPlaying(false);
    setPaused(false);
}

void PlayerEngine::startLoad(const PendingLoad &) {}
void PlayerEngine::pause() { setPaused(true); }
void PlayerEngine::resume() { setPaused(false); }
void PlayerEngine::stop() {
    m_pendingLoad = {};
    clearTracks();
    setBuffering(false);
    setPlaying(false);
    setPaused(false);
}
void PlayerEngine::seek(qint64 positionMs) { setPosition(qMax<qint64>(0, positionMs), true); }
void PlayerEngine::seekRelative(qint64 deltaMs) {
    qint64 next = qMax<qint64>(0, m_positionMs + deltaMs);
    if (m_durationMs > 0)
        next = qMin(next, m_durationMs);
    setPosition(next, true);
}
void PlayerEngine::setVolume(int volume) {
    const int clamped = qBound(0, volume, 100);
    if (m_volume == clamped)
        return;
    m_volume = clamped;
    emit volumeChanged();
}
void PlayerEngine::setMuted(bool muted) {
    if (m_muted == muted)
        return;
    m_muted = muted;
    emit mutedChanged();
}
void PlayerEngine::setAudioTrack(int) {}
void PlayerEngine::setSubtitleTrack(int) {}
void PlayerEngine::setSubtitleMarginY(int) {}
void PlayerEngine::drainEvents() {}

#endif
