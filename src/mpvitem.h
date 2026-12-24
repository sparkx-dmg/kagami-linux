#pragma once

#include <QMutex>
#include <QPointer>
#include <QQuickFramebufferObject>
#include <atomic>
#include <memory>

class PlayerEngine;

// Embedded libmpv OpenGL video surface rendered inside Qt Quick via
// QQuickFramebufferObject. Shares the lazily created mpv handle with
// PlayerEngine and ensures mpv_render_context_free runs before handle teardown.
class MpvItem : public QQuickFramebufferObject {
    Q_OBJECT

public:
    explicit MpvItem(QQuickItem *parent = nullptr);
    ~MpvItem() override;

    Renderer *createRenderer() const override;

    void setPlayerEngine(PlayerEngine *engine);
    PlayerEngine *playerEngine() const { return m_engine.data(); }

#ifdef HAVE_LIBMPV
    struct UpdateBridge {
        QMutex mutex;
        QPointer<MpvItem> item;
        std::atomic_bool updatePending{false};
    };
#endif

protected:
    void releaseResources() override;

private slots:
    void onMpvFrameUpdate();

private:
    QPointer<PlayerEngine> m_engine;
#ifdef HAVE_LIBMPV
    std::shared_ptr<UpdateBridge> m_bridge;
#endif
};
