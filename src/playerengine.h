#pragma once

#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <memory>

class MpvItem;
struct mpv_handle;

// Player engine backed by embedded libmpv rendered inside MpvItem via OpenGL.
// Keeps the mpv handle lazy until first attach/play so app startup stays fast.
class PlayerEngine : public QObject {
    Q_OBJECT
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(QVariantList audioTracks READ audioTracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList subtitleTracks READ subtitleTracks NOTIFY tracksChanged)

public:
#ifdef HAVE_LIBMPV
    struct WakeupBridge {
        QMutex mutex;
        QPointer<PlayerEngine> engine;
    };
    struct MpvHandleBox {
        mpv_handle *handle = nullptr;
        std::shared_ptr<WakeupBridge> wakeup;
        ~MpvHandleBox();
    };
#endif

    explicit PlayerEngine(QObject *parent = nullptr);
    ~PlayerEngine() override;

    bool isAvailable() const { return m_available; }

    Q_INVOKABLE void play(const QString &url, qint64 startPositionMs = 0,
                        const QString &title = {}, const QString &subtitleLang = {});
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 positionMs);
    Q_INVOKABLE void seekRelative(qint64 deltaMs);
    Q_INVOKABLE void setVolume(int volume);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setAudioTrack(int id);
    Q_INVOKABLE void setSubtitleTrack(int id);
    Q_INVOKABLE void setSubtitleMarginY(int marginPx);
    Q_INVOKABLE void attachMpvItem(MpvItem *item);

    void detachMpvItem(MpvItem *item);
    bool ensureInitialized();
    void markRendererReady();

#ifdef HAVE_LIBMPV
    std::shared_ptr<MpvHandleBox> handleBox() const { return m_box; }
#endif

    qint64 positionMs() const { return m_positionMs; }
    qint64 durationMs() const { return m_durationMs; }
    bool playing() const { return m_playing; }
    bool paused() const { return m_paused; }
    bool buffering() const { return m_buffering; }
    int volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    QVariantList audioTracks() const { return m_audioTracks; }
    QVariantList subtitleTracks() const { return m_subtitleTracks; }
    QString error() const { return m_error; }

signals:
    void positionChanged(qint64 positionMs);
    void durationChanged(qint64 durationMs);
    void playingChanged();
    void pausedChanged();
    void bufferingChanged(bool buffering);
    void volumeChanged();
    void mutedChanged();
    void tracksChanged();
    void errorOccurred(const QString &message);
    void playbackFinished();

private slots:
    void drainEvents();

private:
    struct PendingLoad {
        bool valid = false;
        QString url;
        qint64 startPositionMs = 0;
        QString title;
        QString subtitleLang;
    };

    void setPosition(qint64 pos, bool forceEmit = false);
    void setDuration(qint64 dur, bool forceEmit = false);
    void setPlaying(bool playing);
    void setPaused(bool paused);
    void setBuffering(bool buffering);
    void updateBufferingState();
    void setError(const QString &error);
    void startLoad(const PendingLoad &load);
    void clearTracks();

    bool m_available = false;
    QPointer<MpvItem> m_attachedItem;
    bool m_rendererReady = false;
    PendingLoad m_pendingLoad;

#ifdef HAVE_LIBMPV
    std::shared_ptr<MpvHandleBox> m_box;
    void refreshTracksFromNode(const void *nodePtr);
#endif

    bool m_stopping = false;
    bool m_switchingFile = false;
    bool m_playbackFailed = false;
    bool m_pausedForCache = false;
    int m_cacheBufferingState = -1;
    qint64 m_positionMs = 0;
    qint64 m_lastPositionEmitMs = -1;
    qint64 m_lastEmittedPositionMs = -1;
    qint64 m_durationMs = 0;
    bool m_playing = false;
    bool m_paused = false;
    bool m_buffering = false;
    int m_volume = 100;
    bool m_muted = false;
    QVariantList m_audioTracks;
    QVariantList m_subtitleTracks;
    QString m_lastErrorLog;
    QString m_error;
};
