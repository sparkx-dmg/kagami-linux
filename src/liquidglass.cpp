// Real-time OpenGL optical Liquid Glass renderer node (Apple iOS 26/27 physics).
// Uses QSGRenderNode directly inside Qt Quick's OpenGL render pass with a single
// shared shader program & static unit quad per QOpenGLContext (zero FBO overhead).

#include "liquidglass.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QMatrix4x4>
#include <QMetaObject>
#include <QMutex>
#include <QOpenGLBuffer>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QQuickWindow>
#include <QSGRenderNode>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QSGTextureProvider>
#include <QSize>
#include <QVector2D>
#include <QVector4D>
#include <QtQml>

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

namespace {

#if QT_CONFIG(opengl)

struct LiquidGlassParams {
    QSizeF size;
    QSizeF backdropSize{1.0, 1.0};
    QRectF backdropSceneRect;
    QVector2D uvMin{0.0f, 0.0f};
    QVector2D uvMax{1.0f, 1.0f};
    QVector2D subUvMin{0.0f, 0.0f};
    QVector2D subUvSpan{1.0f, 1.0f};
    bool dynamicSceneUv = false;
    QVector2D lightPos{0.22f, 0.14f};
    QVector2D velocity{0.0f, 0.0f};
    QVector2D rippleOrigin{0.5f, 0.5f};
    QColor surfaceColor{24, 24, 27, 132};
    QColor tintColor{0, 0, 0, 0};
    QColor highlightColor{255, 255, 255, 255};
    float radius = 12.0f;
    float isLight = 0.0f;
    float hasBackdrop = 0.0f;
    float sheenStrength = 1.0f;
    float topRimOpacity = 0.46f;
    float saturationBoost = 0.30f;
    float refractionStrength = 1.0f;
    float dispersionStrength = 1.0f;
    float showBorder = 1.0f;
    float borderWidth = 1.0f;
    float pointerInside = 0.0f;
    float liquidPulse = 0.0f;
    float rippleProgress = 0.0f;
    float rippleStrength = 0.0f;
    GLuint backdropTexId = 0;
};

struct LiquidGlassShaderCache {
    QOpenGLShaderProgram program;
    QOpenGLVertexArrayObject vao;
    QOpenGLBuffer vbo{QOpenGLBuffer::VertexBuffer};
    bool ready = false;
    bool failed = false;

    int locMvp = -1;
    int locSize = -1;
    int locBackdrop = -1;
    int locBackdropSize = -1;
    int locUvMin = -1;
    int locUvMax = -1;
    int locLightPos = -1;
    int locVelocity = -1;
    int locRippleOrigin = -1;
    int locSurfaceColor = -1;
    int locTintColor = -1;
    int locHighlightColor = -1;
    int locRadius = -1;
    int locOpacity = -1;
    int locIsLight = -1;
    int locHasBackdrop = -1;
    int locSheenStrength = -1;
    int locTopRimOpacity = -1;
    int locSaturationBoost = -1;
    int locRefractionStrength = -1;
    int locDispersionStrength = -1;
    int locShowBorder = -1;
    int locBorderWidth = -1;
    int locPointerInside = -1;
    int locLiquidPulse = -1;
    int locRippleProgress = -1;
    int locRippleStrength = -1;
};

QByteArray loadShaderSource(const char *path) {
    QFile file(QString::fromLatin1(path));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "LiquidGlass: failed to open shader" << path;
        return {};
    }
    return file.readAll();
}

std::unordered_map<QOpenGLContext *, std::unique_ptr<LiquidGlassShaderCache>> g_shaderCaches;
QMutex g_cacheMutex;

LiquidGlassShaderCache *acquireShaderCache(QOpenGLContext *ctx) {
    if (!ctx)
        return nullptr;

    {
        QMutexLocker lock(&g_cacheMutex);
        auto it = g_shaderCaches.find(ctx);
        if (it != g_shaderCaches.end()) {
            if (it->second->failed)
                return nullptr;
            if (it->second->ready)
                return it->second.get();
        }
    }

    auto cache = std::make_unique<LiquidGlassShaderCache>();
    const QByteArray vertBody = loadShaderSource(":/shaders/liquidglass.vert");
    const QByteArray fragBody = loadShaderSource(":/shaders/liquidglass.frag");
    if (vertBody.isEmpty() || fragBody.isEmpty()) {
        cache->failed = true;
        return nullptr;
    }

    QByteArray vertHeader;
    QByteArray fragHeader;
    if (ctx->isOpenGLES()) {
        vertHeader = "#version 300 es\nprecision highp float;\n";
        fragHeader = "#version 300 es\nprecision highp float;\n";
    } else {
        vertHeader = "#version 150 core\n";
        fragHeader = "#version 150 core\n";
    }

    cache->program.bindAttributeLocation("aPos", 0);
    if (!cache->program.addShaderFromSourceCode(QOpenGLShader::Vertex, vertHeader + vertBody)
        || !cache->program.addShaderFromSourceCode(QOpenGLShader::Fragment, fragHeader + fragBody)
        || !cache->program.link()) {
        qWarning() << "LiquidGlass: shader compile/link failed:" << cache->program.log();
        cache->failed = true;
        LiquidGlassShaderCache *raw = cache.get();
        {
            QMutexLocker lock(&g_cacheMutex);
            g_shaderCaches[ctx] = std::move(cache);
        }
        Q_UNUSED(raw);
        return nullptr;
    }

    cache->locMvp = cache->program.uniformLocation("uMvp");
    cache->locSize = cache->program.uniformLocation("uSize");
    cache->locBackdrop = cache->program.uniformLocation("uBackdrop");
    cache->locBackdropSize = cache->program.uniformLocation("uBackdropSize");
    cache->locUvMin = cache->program.uniformLocation("uUvMin");
    cache->locUvMax = cache->program.uniformLocation("uUvMax");
    cache->locLightPos = cache->program.uniformLocation("uLightPos");
    cache->locVelocity = cache->program.uniformLocation("uVelocity");
    cache->locRippleOrigin = cache->program.uniformLocation("uRippleOrigin");
    cache->locSurfaceColor = cache->program.uniformLocation("uSurfaceColor");
    cache->locTintColor = cache->program.uniformLocation("uTintColor");
    cache->locHighlightColor = cache->program.uniformLocation("uHighlightColor");
    cache->locRadius = cache->program.uniformLocation("uRadius");
    cache->locOpacity = cache->program.uniformLocation("uOpacity");
    cache->locIsLight = cache->program.uniformLocation("uIsLight");
    cache->locHasBackdrop = cache->program.uniformLocation("uHasBackdrop");
    cache->locSheenStrength = cache->program.uniformLocation("uSheenStrength");
    cache->locTopRimOpacity = cache->program.uniformLocation("uTopRimOpacity");
    cache->locSaturationBoost = cache->program.uniformLocation("uSaturationBoost");
    cache->locRefractionStrength = cache->program.uniformLocation("uRefractionStrength");
    cache->locDispersionStrength = cache->program.uniformLocation("uDispersionStrength");
    cache->locShowBorder = cache->program.uniformLocation("uShowBorder");
    cache->locBorderWidth = cache->program.uniformLocation("uBorderWidth");
    cache->locPointerInside = cache->program.uniformLocation("uPointerInside");
    cache->locLiquidPulse = cache->program.uniformLocation("uLiquidPulse");
    cache->locRippleProgress = cache->program.uniformLocation("uRippleProgress");
    cache->locRippleStrength = cache->program.uniformLocation("uRippleStrength");

    // Static unit quad: (0,0), (1,0), (0,1), (1,1) — scaled in vertex shader by uSize.
    static constexpr GLfloat kQuadVerts[] = {
        0.0f, 0.0f,
        1.0f, 0.0f,
        0.0f, 1.0f,
        1.0f, 1.0f,
    };

    cache->vao.create();
    cache->vao.bind();
    cache->vbo.create();
    cache->vbo.setUsagePattern(QOpenGLBuffer::StaticDraw);
    cache->vbo.bind();
    cache->vbo.allocate(kQuadVerts, sizeof(kQuadVerts));
    cache->program.enableAttributeArray(0);
    cache->program.setAttributeBuffer(0, GL_FLOAT, 0, 2, 2 * sizeof(GLfloat));
    cache->vbo.release();
    cache->vao.release();
    cache->ready = true;

    LiquidGlassShaderCache *result = cache.get();
    {
        QMutexLocker lock(&g_cacheMutex);
        g_shaderCaches[ctx] = std::move(cache);
    }

    QObject::connect(ctx, &QOpenGLContext::aboutToBeDestroyed, ctx, [ctx]() {
        // Must delete GL objects while the context is still current (which it is during aboutToBeDestroyed).
        QMutexLocker lock(&g_cacheMutex);
        auto it = g_shaderCaches.find(ctx);
        if (it != g_shaderCaches.end()) {
            it->second->vbo.destroy();
            it->second->vao.destroy();
            it->second->program.removeAllShaders();
            g_shaderCaches.erase(it);
        }
    }, Qt::DirectConnection);

    return result;
}

class LiquidGlassRenderNode final : public QSGRenderNode {
public:
    void setParams(const LiquidGlassParams &params) {
        m_params = params;
        markDirty(QSGNode::DirtyMaterial);
    }

    RenderingFlags flags() const override {
        return BoundedRectRendering;
    }

    StateFlags changedStates() const override {
        return BlendState | DepthState | CullState;
    }

    QRectF rect() const override {
        return QRectF(0.0, 0.0, m_params.size.width(), m_params.size.height());
    }

    void render(const RenderState *state) override {
        if (m_params.size.width() <= 1.0 || m_params.size.height() <= 1.0)
            return;

        QOpenGLContext *ctx = QOpenGLContext::currentContext();
        if (!ctx)
            return;

        LiquidGlassShaderCache *cache = acquireShaderCache(ctx);
        if (!cache || !cache->ready)
            return;

        QOpenGLFunctions *f = ctx->functions();
        if (!f)
            return;

        // Preserve host renderer state that QRhi doesn't unconditionally reset.
        GLint prevProgram = 0;
        GLint prevVao = 0;
        GLint prevActiveTex = GL_TEXTURE0;
        GLint prevTex2D = 0;
        f->glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
        f->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        f->glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTex);
        f->glActiveTexture(GL_TEXTURE0);
        f->glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex2D);

        // Premultiplied alpha composite; leave scissor/stencil/viewport untouched so
        // Flickable/ScrollView clipping and grabWindow() work seamlessly.
        f->glDisable(GL_DEPTH_TEST);
        f->glDisable(GL_CULL_FACE);
        f->glEnable(GL_BLEND);
        f->glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        const QMatrix4x4 *proj = state->projectionMatrix();
        const QMatrix4x4 *mv = matrix();
        QMatrix4x4 mvp;
        if (proj && mv)
            mvp = (*proj) * (*mv);
        else if (proj)
            mvp = *proj;
        else if (mv)
            mvp = *mv;

        cache->program.bind();
        cache->program.setUniformValue(cache->locMvp, mvp);
        cache->program.setUniformValue(
            cache->locSize,
            QVector2D(static_cast<float>(m_params.size.width()),
                      static_cast<float>(m_params.size.height())));
        cache->program.setUniformValue(
            cache->locBackdropSize,
            QVector2D(static_cast<float>(qMax<qreal>(1.0, m_params.backdropSize.width())),
                      static_cast<float>(qMax<qreal>(1.0, m_params.backdropSize.height()))));
        // Compute exact live UV coordinates every frame (tracks scrolling/animations at 120fps with zero JS).
        QVector2D uvMin = m_params.uvMin;
        QVector2D uvMax = m_params.uvMax;
        if (m_params.dynamicSceneUv && m_params.backdropSceneRect.width() > 1.0 && m_params.backdropSceneRect.height() > 1.0) {
            const QPointF p0 = mv ? mv->map(QPointF(0.0, 0.0)) : QPointF(0.0, 0.0);
            const QPointF p1 = mv ? mv->map(QPointF(m_params.size.width(), m_params.size.height()))
                                  : QPointF(m_params.size.width(), m_params.size.height());
            const double bw = m_params.backdropSceneRect.width();
            const double bh = m_params.backdropSceneRect.height();
            const double nx0 = std::clamp((std::min(p0.x(), p1.x()) - m_params.backdropSceneRect.x()) / bw, 0.0, 1.0);
            const double ny0 = std::clamp((std::min(p0.y(), p1.y()) - m_params.backdropSceneRect.y()) / bh, 0.0, 1.0);
            const double nx1 = std::clamp((std::max(p0.x(), p1.x()) - m_params.backdropSceneRect.x()) / bw, nx0, 1.0);
            const double ny1 = std::clamp((std::max(p0.y(), p1.y()) - m_params.backdropSceneRect.y()) / bh, ny0, 1.0);
            uvMin = QVector2D(
                static_cast<float>(m_params.subUvMin.x() + nx0 * m_params.subUvSpan.x()),
                static_cast<float>(m_params.subUvMin.y() + ny0 * m_params.subUvSpan.y()));
            uvMax = QVector2D(
                static_cast<float>(m_params.subUvMin.x() + nx1 * m_params.subUvSpan.x()),
                static_cast<float>(m_params.subUvMin.y() + ny1 * m_params.subUvSpan.y()));
        }

        cache->program.setUniformValue(cache->locUvMin, uvMin);
        cache->program.setUniformValue(cache->locUvMax, uvMax);
        cache->program.setUniformValue(cache->locLightPos, m_params.lightPos);
        cache->program.setUniformValue(cache->locVelocity, m_params.velocity);
        cache->program.setUniformValue(cache->locRippleOrigin, m_params.rippleOrigin);
        cache->program.setUniformValue(
            cache->locSurfaceColor,
            QVector4D(m_params.surfaceColor.redF(),
                      m_params.surfaceColor.greenF(),
                      m_params.surfaceColor.blueF(),
                      m_params.surfaceColor.alphaF()));
        cache->program.setUniformValue(
            cache->locTintColor,
            QVector4D(m_params.tintColor.redF(),
                      m_params.tintColor.greenF(),
                      m_params.tintColor.blueF(),
                      m_params.tintColor.alphaF()));
        cache->program.setUniformValue(
            cache->locHighlightColor,
            QVector4D(m_params.highlightColor.redF(),
                      m_params.highlightColor.greenF(),
                      m_params.highlightColor.blueF(),
                      m_params.highlightColor.alphaF()));
        cache->program.setUniformValue(cache->locRadius, m_params.radius);
        cache->program.setUniformValue(cache->locOpacity, static_cast<float>(inheritedOpacity()));
        cache->program.setUniformValue(cache->locIsLight, m_params.isLight);
        cache->program.setUniformValue(cache->locSheenStrength, m_params.sheenStrength);
        cache->program.setUniformValue(cache->locTopRimOpacity, m_params.topRimOpacity);
        cache->program.setUniformValue(cache->locSaturationBoost, m_params.saturationBoost);
        cache->program.setUniformValue(cache->locRefractionStrength, m_params.refractionStrength);
        cache->program.setUniformValue(cache->locDispersionStrength, m_params.dispersionStrength);
        cache->program.setUniformValue(cache->locShowBorder, m_params.showBorder);
        cache->program.setUniformValue(cache->locBorderWidth, m_params.borderWidth);
        cache->program.setUniformValue(cache->locPointerInside, m_params.pointerInside);
        cache->program.setUniformValue(cache->locLiquidPulse, m_params.liquidPulse);
        cache->program.setUniformValue(cache->locRippleProgress, m_params.rippleProgress);
        cache->program.setUniformValue(cache->locRippleStrength, m_params.rippleStrength);

        const bool bindBackdrop = (m_params.hasBackdrop > 0.5f && m_params.backdropTexId != 0);
        cache->program.setUniformValue(cache->locBackdrop, 0);
        cache->program.setUniformValue(cache->locHasBackdrop, bindBackdrop ? 1.0f : 0.0f);
        if (bindBackdrop)
            f->glBindTexture(GL_TEXTURE_2D, m_params.backdropTexId);

        cache->vao.bind();
        f->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        cache->vao.release();

        cache->program.release();

        // Restore prior OpenGL bindings cleanly.
        f->glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex2D));
        f->glActiveTexture(static_cast<GLenum>(prevActiveTex));
        f->glUseProgram(static_cast<GLuint>(prevProgram));
        // Restore VAO through Qt's OpenGL context functions if available.
        using BindVertexArrayFn = void(QOPENGLF_APIENTRYP)(GLuint);
        auto glBindVertexArrayFn = reinterpret_cast<BindVertexArrayFn>(
            ctx->getProcAddress("glBindVertexArray"));
        if (glBindVertexArrayFn)
            glBindVertexArrayFn(static_cast<GLuint>(prevVao));
    }

private:
    LiquidGlassParams m_params;
};

#endif // QT_CONFIG(opengl)

void registerLiquidGlassAtStartup() {
    LiquidGlassItem::registerQmlType();
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(registerLiquidGlassAtStartup)

void LiquidGlassItem::registerQmlType() {
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    qmlRegisterType<LiquidGlassItem>("Kagami", 1, 0, "LiquidGlassItem");
}

LiquidGlassItem::LiquidGlassItem(QQuickItem *parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
}

LiquidGlassItem::~LiquidGlassItem() = default;

bool LiquidGlassItem::isTextureProviderItem(QQuickItem *item) const {
    return item && item->isTextureProvider();
}

void LiquidGlassItem::setBackdropItem(QQuickItem *item) {
    if (m_backdropItem.data() == item)
        return;
    m_backdropItem = item;
    m_backdropRetries = 0;
    emit backdropItemChanged();
    update();
}

void LiquidGlassItem::setUseFullItemUv(bool value) {
    if (m_useFullItemUv == value)
        return;
    m_useFullItemUv = value;
    emit useFullItemUvChanged();
    update();
}

void LiquidGlassItem::setSampleRect(const QRectF &rect) {
    if (m_sampleRect == rect)
        return;
    m_sampleRect = rect;
    emit sampleRectChanged();
    update();
}

void LiquidGlassItem::setSurfaceColor(const QColor &color) {
    if (m_surfaceColor == color)
        return;
    m_surfaceColor = color;
    emit surfaceColorChanged();
    update();
}

void LiquidGlassItem::setTintColor(const QColor &color) {
    if (m_tintColor == color)
        return;
    m_tintColor = color;
    emit tintColorChanged();
    update();
}

void LiquidGlassItem::setHighlightColor(const QColor &color) {
    if (m_highlightColor == color)
        return;
    m_highlightColor = color;
    emit highlightColorChanged();
    update();
}

void LiquidGlassItem::setRadius(qreal value) {
    if (qFuzzyCompare(m_radius + 1.0, value + 1.0))
        return;
    m_radius = value;
    emit radiusChanged();
    update();
}

void LiquidGlassItem::setIsLight(bool value) {
    if (m_isLight == value)
        return;
    m_isLight = value;
    emit isLightChanged();
    update();
}

void LiquidGlassItem::setSheenStrength(qreal value) {
    if (qFuzzyCompare(m_sheenStrength + 1.0, value + 1.0))
        return;
    m_sheenStrength = value;
    emit sheenStrengthChanged();
    update();
}

void LiquidGlassItem::setTopRimOpacity(qreal value) {
    if (qFuzzyCompare(m_topRimOpacity + 1.0, value + 1.0))
        return;
    m_topRimOpacity = value;
    emit topRimOpacityChanged();
    update();
}

void LiquidGlassItem::setSaturationBoost(qreal value) {
    if (qFuzzyCompare(m_saturationBoost + 1.0, value + 1.0))
        return;
    m_saturationBoost = value;
    emit saturationBoostChanged();
    update();
}

void LiquidGlassItem::setRefractionStrength(qreal value) {
    if (qFuzzyCompare(m_refractionStrength + 1.0, value + 1.0))
        return;
    m_refractionStrength = value;
    emit refractionStrengthChanged();
    update();
}

void LiquidGlassItem::setDispersionStrength(qreal value) {
    if (qFuzzyCompare(m_dispersionStrength + 1.0, value + 1.0))
        return;
    m_dispersionStrength = value;
    emit dispersionStrengthChanged();
    update();
}

void LiquidGlassItem::setShowBorder(bool value) {
    if (m_showBorder == value)
        return;
    m_showBorder = value;
    emit showBorderChanged();
    update();
}

void LiquidGlassItem::setBorderWidth(qreal value) {
    if (qFuzzyCompare(m_borderWidth + 1.0, value + 1.0))
        return;
    m_borderWidth = value;
    emit borderWidthChanged();
    update();
}

void LiquidGlassItem::setLightX(qreal value) {
    if (qFuzzyCompare(m_lightX + 1.0, value + 1.0))
        return;
    m_lightX = value;
    emit lightXChanged();
    update();
}

void LiquidGlassItem::setLightY(qreal value) {
    if (qFuzzyCompare(m_lightY + 1.0, value + 1.0))
        return;
    m_lightY = value;
    emit lightYChanged();
    update();
}

void LiquidGlassItem::setPointerInside(bool value) {
    if (m_pointerInside == value)
        return;
    m_pointerInside = value;
    emit pointerInsideChanged();
    update();
}

void LiquidGlassItem::setVelocityX(qreal value) {
    if (qFuzzyCompare(m_velocityX + 1.0, value + 1.0))
        return;
    m_velocityX = value;
    emit velocityXChanged();
    update();
}

void LiquidGlassItem::setVelocityY(qreal value) {
    if (qFuzzyCompare(m_velocityY + 1.0, value + 1.0))
        return;
    m_velocityY = value;
    emit velocityYChanged();
    update();
}

void LiquidGlassItem::setLiquidPulse(qreal value) {
    if (qFuzzyCompare(m_liquidPulse + 1.0, value + 1.0))
        return;
    m_liquidPulse = value;
    emit liquidPulseChanged();
    update();
}

void LiquidGlassItem::setRippleOriginX(qreal value) {
    if (qFuzzyCompare(m_rippleOriginX + 1.0, value + 1.0))
        return;
    m_rippleOriginX = value;
    emit rippleOriginXChanged();
    update();
}

void LiquidGlassItem::setRippleOriginY(qreal value) {
    if (qFuzzyCompare(m_rippleOriginY + 1.0, value + 1.0))
        return;
    m_rippleOriginY = value;
    emit rippleOriginYChanged();
    update();
}

void LiquidGlassItem::setRippleProgress(qreal value) {
    if (qFuzzyCompare(m_rippleProgress + 1.0, value + 1.0))
        return;
    m_rippleProgress = value;
    emit rippleProgressChanged();
    update();
}

void LiquidGlassItem::setRippleStrength(qreal value) {
    if (qFuzzyCompare(m_rippleStrength + 1.0, value + 1.0))
        return;
    m_rippleStrength = value;
    emit rippleStrengthChanged();
    update();
}

void LiquidGlassItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

void LiquidGlassItem::onBackdropRetry() {
    m_retryScheduled = false;
    update();
}

QSGNode *LiquidGlassItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
#if QT_CONFIG(opengl)
    QQuickWindow *win = window();
    if (!win || !win->rendererInterface()
        || win->rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL) {
        delete oldNode;
        return nullptr;
    }

    if (width() <= 1.0 || height() <= 1.0) {
        delete oldNode;
        return nullptr;
    }

    auto *node = static_cast<LiquidGlassRenderNode *>(oldNode);
    if (!node)
        node = new LiquidGlassRenderNode();

    LiquidGlassParams p;
    p.size = QSizeF(width(), height());
    p.surfaceColor = m_surfaceColor;
    p.tintColor = m_tintColor;
    p.highlightColor = m_highlightColor;
    p.radius = static_cast<float>(qMax<qreal>(0.0, m_radius));
    p.isLight = m_isLight ? 1.0f : 0.0f;
    p.sheenStrength = static_cast<float>(std::clamp<qreal>(m_sheenStrength, 0.0, 4.0));
    p.topRimOpacity = static_cast<float>(std::clamp<qreal>(m_topRimOpacity, 0.0, 2.0));
    p.saturationBoost = static_cast<float>(std::clamp<qreal>(m_saturationBoost, -1.0, 2.0));
    p.refractionStrength = static_cast<float>(std::clamp<qreal>(m_refractionStrength, 0.0, 3.0));
    p.dispersionStrength = static_cast<float>(std::clamp<qreal>(m_dispersionStrength, 0.0, 3.0));
    p.showBorder = m_showBorder ? 1.0f : 0.0f;
    p.borderWidth = static_cast<float>(qMax<qreal>(0.0, m_borderWidth));
    p.lightPos = QVector2D(
        static_cast<float>(std::clamp<qreal>(m_lightX, 0.0, 1.0)),
        static_cast<float>(std::clamp<qreal>(m_lightY, 0.0, 1.0)));
    p.pointerInside = m_pointerInside ? 1.0f : 0.0f;
    p.velocity = QVector2D(
        static_cast<float>(std::clamp<qreal>(m_velocityX, -80.0, 80.0)),
        static_cast<float>(std::clamp<qreal>(m_velocityY, -80.0, 80.0)));
    p.liquidPulse = static_cast<float>(std::clamp<qreal>(m_liquidPulse, 0.0, 2.0));
    p.rippleOrigin = QVector2D(
        static_cast<float>(std::clamp<qreal>(m_rippleOriginX, 0.0, 1.0)),
        static_cast<float>(std::clamp<qreal>(m_rippleOriginY, 0.0, 1.0)));
    p.rippleProgress = static_cast<float>(std::clamp<qreal>(m_rippleProgress, 0.0, 1.5));
    p.rippleStrength = static_cast<float>(std::clamp<qreal>(m_rippleStrength, 0.0, 2.0));

    // Safely sample live backdrop texture directly from Qt Quick's texture provider (zero extra FBO).
    QQuickItem *backdrop = m_backdropItem.data();
    if (backdrop && backdrop->window() == win && backdrop->isTextureProvider()) {
        if (QSGTextureProvider *tp = backdrop->textureProvider()) {
            if (QSGTexture *tex = tp->texture()) {
                if (auto *glTex = tex->nativeInterface<QNativeInterface::QSGOpenGLTexture>()) {
                    const GLuint texId = glTex->nativeTexture();
                    if (texId != 0) {
                        const QSize texSize = tex->textureSize();
                        const QRectF sub = tex->normalizedTextureSubRect();
                        const qreal bw = qMax<qreal>(1.0, backdrop->width());
                        const qreal bh = qMax<qreal>(1.0, backdrop->height());

                        p.subUvMin = QVector2D(static_cast<float>(sub.x()), static_cast<float>(sub.y()));
                        p.subUvSpan = QVector2D(static_cast<float>(sub.width()), static_cast<float>(sub.height()));

                        if (m_useFullItemUv) {
                            p.uvMin = QVector2D(static_cast<float>(sub.x()), static_cast<float>(sub.y()));
                            p.uvMax = QVector2D(
                                static_cast<float>(sub.x() + sub.width()),
                                static_cast<float>(sub.y() + sub.height()));
                            p.dynamicSceneUv = false;
                        } else {
                            // Map live via QSGRenderNode::matrix() in render() so scrolling updates at 120fps.
                            const QRectF sceneRect = backdrop->mapRectToScene(QRectF(0.0, 0.0, bw, bh));
                            p.backdropSceneRect = sceneRect;
                            p.dynamicSceneUv = (sceneRect.width() > 1.0 && sceneRect.height() > 1.0);

                            const qreal nx0 = std::clamp<qreal>(m_sampleRect.x() / bw, 0.0, 1.0);
                            const qreal ny0 = std::clamp<qreal>(m_sampleRect.y() / bh, 0.0, 1.0);
                            const qreal nx1 = std::clamp<qreal>((m_sampleRect.x() + m_sampleRect.width()) / bw, nx0, 1.0);
                            const qreal ny1 = std::clamp<qreal>((m_sampleRect.y() + m_sampleRect.height()) / bh, ny0, 1.0);

                            p.uvMin = QVector2D(
                                static_cast<float>(sub.x() + nx0 * sub.width()),
                                static_cast<float>(sub.y() + ny0 * sub.height()));
                            p.uvMax = QVector2D(
                                static_cast<float>(sub.x() + nx1 * sub.width()),
                                static_cast<float>(sub.y() + ny1 * sub.height()));
                        }
                        p.backdropSize = QSizeF(
                            qMax(1, texSize.width()),
                            qMax(1, texSize.height()));
                        p.backdropTexId = texId;
                        p.hasBackdrop = 1.0f;
                        m_backdropRetries = 0;
                    }
                }
            } else if (m_backdropRetries < 6 && !m_retryScheduled) {
                // First frame: ShaderEffectSource may not have rendered its texture yet.
                ++m_backdropRetries;
                m_retryScheduled = true;
                QMetaObject::invokeMethod(this, "onBackdropRetry", Qt::QueuedConnection);
            }
        }
    }

    node->setParams(p);
    return node;
#else
    delete oldNode;
    return nullptr;
#endif
}
