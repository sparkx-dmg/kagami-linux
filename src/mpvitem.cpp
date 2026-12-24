// Embedded libmpv OpenGL renderer item for Qt Quick.
#include "mpvitem.h"

#include "playerengine.h"

#include <QDebug>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QQuickOpenGLUtils>

#ifdef HAVE_LIBMPV
#include <mpv/client.h>
#include <mpv/render_gl.h>

namespace {

void *getGlProcAddress(void *ctx, const char *name) {
    Q_UNUSED(ctx);
    QOpenGLContext *glctx = QOpenGLContext::currentContext();
    if (!glctx)
        return nullptr;
    return reinterpret_cast<void *>(glctx->getProcAddress(name));
}

void onMpvRenderUpdate(void *ctx) {
    auto *bridge = static_cast<MpvItem::UpdateBridge *>(ctx);
    if (!bridge || bridge->updatePending.exchange(true, std::memory_order_acq_rel))
        return;
    QPointer<MpvItem> item;
    {
        QMutexLocker lock(&bridge->mutex);
        item = bridge->item;
    }
    if (!item) {
        bridge->updatePending.store(false, std::memory_order_release);
        return;
    }
    if (!QMetaObject::invokeMethod(item.data(), "onMpvFrameUpdate", Qt::QueuedConnection))
        bridge->updatePending.store(false, std::memory_order_release);
}

class MpvRenderer final : public QQuickFramebufferObject::Renderer {
public:
    MpvRenderer(std::shared_ptr<MpvItem::UpdateBridge> bridge,
                QPointer<PlayerEngine> engine,
                std::shared_ptr<PlayerEngine::MpvHandleBox> box)
        : m_bridge(std::move(bridge)),
          m_engine(std::move(engine)),
          m_box(std::move(box)) {}

    ~MpvRenderer() override {
        if (m_renderCtx) {
            mpv_render_context_set_update_callback(m_renderCtx, nullptr, nullptr);
            mpv_render_context_free(m_renderCtx);
            m_renderCtx = nullptr;
        }
        // Release m_box only AFTER mpv_render_context_free completes so
        // mpv_terminate_destroy never runs while a render context is alive.
        m_box.reset();
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override {
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::NoAttachment);
        return new QOpenGLFramebufferObject(size, format);
    }

    void synchronize(QQuickFramebufferObject *item) override {
        auto *mpvItem = static_cast<MpvItem *>(item);
        if (!mpvItem)
            return;
        if (m_bridge && mpvItem->window()) {
            QMutexLocker lock(&m_bridge->mutex);
            if (!m_bridge->item)
                m_bridge->item = mpvItem;
        }
        if (!m_engine && mpvItem->playerEngine())
            m_engine = mpvItem->playerEngine();
        if (m_engine && !m_box)
            m_box = m_engine->handleBox();
    }

    void render() override {
        auto notifyReady = [this] {
            if (!m_engine || m_readyNotified)
                return;
            m_readyNotified = true;
            QMetaObject::invokeMethod(m_engine.data(), [engine = m_engine] {
                if (engine)
                    engine->markRendererReady();
            }, Qt::QueuedConnection);
        };

        if (!m_renderCtx) {
            if (!m_box || !m_box->handle || !QOpenGLContext::currentContext())
                return;

            mpv_opengl_init_params glInit{};
            glInit.get_proc_address = getGlProcAddress;
            glInit.get_proc_address_ctx = nullptr;

            mpv_render_param params[] = {
                {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
                {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            };

            const int err = mpv_render_context_create(&m_renderCtx, m_box->handle, params);
            if (err < 0 || !m_renderCtx) {
                qWarning() << "MpvRenderer: mpv_render_context_create failed:" << mpv_error_string(err);
                m_renderCtx = nullptr;
                notifyReady();
                return;
            }

            if (m_bridge)
                mpv_render_context_set_update_callback(m_renderCtx, onMpvRenderUpdate, m_bridge.get());
            notifyReady();
        }

        QOpenGLFramebufferObject *fbo = framebufferObject();
        if (!fbo || !m_renderCtx || fbo->width() <= 0 || fbo->height() <= 0)
            return;

        mpv_opengl_fbo mpfbo{};
        mpfbo.fbo = static_cast<int>(fbo->handle());
        mpfbo.w = fbo->width();
        mpfbo.h = fbo->height();
        mpfbo.internal_format = 0;

        int flipY = 0;
        int blockForTarget = 0;
        mpv_render_param renderParams[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &mpfbo},
            {MPV_RENDER_PARAM_FLIP_Y, &flipY},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &blockForTarget},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        mpv_render_context_render(m_renderCtx, renderParams);
        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    std::shared_ptr<MpvItem::UpdateBridge> m_bridge;
    QPointer<PlayerEngine> m_engine;
    std::shared_ptr<PlayerEngine::MpvHandleBox> m_box;
    mpv_render_context *m_renderCtx = nullptr;
    bool m_readyNotified = false;
};

} // namespace

MpvItem::MpvItem(QQuickItem *parent)
    : QQuickFramebufferObject(parent),
      m_bridge(std::make_shared<UpdateBridge>()) {
    m_bridge->item = this;
    // libmpv with FLIP_Y=0 writes top-down (row 0 = top), matching Qt Quick's
    // default unmirrored FBO orientation. Enabling mirrorVertically flips it upside down.
    setMirrorVertically(false);
    setTextureFollowsItemSize(true);
}

MpvItem::~MpvItem() {
    {
        QMutexLocker lock(&m_bridge->mutex);
        m_bridge->item = nullptr;
    }
    if (m_engine)
        m_engine->detachMpvItem(this);
}

QQuickFramebufferObject::Renderer *MpvItem::createRenderer() const {
    std::shared_ptr<PlayerEngine::MpvHandleBox> box;
    if (m_engine)
        box = m_engine->handleBox();
    return new MpvRenderer(m_bridge, m_engine, std::move(box));
}

void MpvItem::setPlayerEngine(PlayerEngine *engine) {
    if (m_engine == engine)
        return;
    if (m_engine)
        m_engine->detachMpvItem(this);
    m_engine = engine;
    if (m_engine) {
        m_engine->ensureInitialized();
        update();
    }
}

void MpvItem::releaseResources() {
    {
        QMutexLocker lock(&m_bridge->mutex);
        m_bridge->item = nullptr;
        m_bridge->updatePending.store(false, std::memory_order_release);
    }
    if (m_engine)
        m_engine->detachMpvItem(this);
    QQuickFramebufferObject::releaseResources();
}

void MpvItem::onMpvFrameUpdate() {
    m_bridge->updatePending.store(false, std::memory_order_release);
    update();
}

#else

MpvItem::MpvItem(QQuickItem *parent) : QQuickFramebufferObject(parent) {
    setMirrorVertically(false);
    setTextureFollowsItemSize(true);
}

MpvItem::~MpvItem() {
    if (m_engine)
        m_engine->detachMpvItem(this);
}

QQuickFramebufferObject::Renderer *MpvItem::createRenderer() const {
    return nullptr;
}

void MpvItem::setPlayerEngine(PlayerEngine *engine) {
    if (m_engine == engine)
        return;
    if (m_engine)
        m_engine->detachMpvItem(this);
    m_engine = engine;
}

void MpvItem::releaseResources() {
    if (m_engine)
        m_engine->detachMpvItem(this);
    QQuickFramebufferObject::releaseResources();
}

void MpvItem::onMpvFrameUpdate() {}

#endif
