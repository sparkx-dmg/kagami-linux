#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>

// Real-time OpenGL optical Liquid Glass surface node (Apple iOS 26/27 physics).
// Renders directly inside Qt Quick's live OpenGL pass via QSGRenderNode (zero
// per-instance FBO allocations, single shared compiled shader program per GL context).
// Safely becomes a no-op on Software / non-OpenGL backends (used by offscreen tests).
class LiquidGlassItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *backdropItem READ backdropItem WRITE setBackdropItem NOTIFY backdropItemChanged)
    Q_PROPERTY(bool useFullItemUv READ useFullItemUv WRITE setUseFullItemUv NOTIFY useFullItemUvChanged)
    Q_PROPERTY(QRectF sampleRect READ sampleRect WRITE setSampleRect NOTIFY sampleRectChanged)
    Q_PROPERTY(QColor surfaceColor READ surfaceColor WRITE setSurfaceColor NOTIFY surfaceColorChanged)
    Q_PROPERTY(QColor tintColor READ tintColor WRITE setTintColor NOTIFY tintColorChanged)
    Q_PROPERTY(QColor highlightColor READ highlightColor WRITE setHighlightColor NOTIFY highlightColorChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(bool isLight READ isLight WRITE setIsLight NOTIFY isLightChanged)
    Q_PROPERTY(qreal sheenStrength READ sheenStrength WRITE setSheenStrength NOTIFY sheenStrengthChanged)
    Q_PROPERTY(qreal topRimOpacity READ topRimOpacity WRITE setTopRimOpacity NOTIFY topRimOpacityChanged)
    Q_PROPERTY(qreal saturationBoost READ saturationBoost WRITE setSaturationBoost NOTIFY saturationBoostChanged)
    Q_PROPERTY(qreal refractionStrength READ refractionStrength WRITE setRefractionStrength NOTIFY refractionStrengthChanged)
    Q_PROPERTY(qreal dispersionStrength READ dispersionStrength WRITE setDispersionStrength NOTIFY dispersionStrengthChanged)
    Q_PROPERTY(bool showBorder READ showBorder WRITE setShowBorder NOTIFY showBorderChanged)
    Q_PROPERTY(qreal borderWidth READ borderWidth WRITE setBorderWidth NOTIFY borderWidthChanged)
    Q_PROPERTY(qreal lightX READ lightX WRITE setLightX NOTIFY lightXChanged)
    Q_PROPERTY(qreal lightY READ lightY WRITE setLightY NOTIFY lightYChanged)
    Q_PROPERTY(bool pointerInside READ pointerInside WRITE setPointerInside NOTIFY pointerInsideChanged)
    Q_PROPERTY(qreal velocityX READ velocityX WRITE setVelocityX NOTIFY velocityXChanged)
    Q_PROPERTY(qreal velocityY READ velocityY WRITE setVelocityY NOTIFY velocityYChanged)
    Q_PROPERTY(qreal liquidPulse READ liquidPulse WRITE setLiquidPulse NOTIFY liquidPulseChanged)
    Q_PROPERTY(qreal rippleOriginX READ rippleOriginX WRITE setRippleOriginX NOTIFY rippleOriginXChanged)
    Q_PROPERTY(qreal rippleOriginY READ rippleOriginY WRITE setRippleOriginY NOTIFY rippleOriginYChanged)
    Q_PROPERTY(qreal rippleProgress READ rippleProgress WRITE setRippleProgress NOTIFY rippleProgressChanged)
    Q_PROPERTY(qreal rippleStrength READ rippleStrength WRITE setRippleStrength NOTIFY rippleStrengthChanged)

public:
    explicit LiquidGlassItem(QQuickItem *parent = nullptr);
    ~LiquidGlassItem() override;

    static void registerQmlType();

    Q_INVOKABLE bool isTextureProviderItem(QQuickItem *item) const;

    QQuickItem *backdropItem() const { return m_backdropItem.data(); }
    void setBackdropItem(QQuickItem *item);

    bool useFullItemUv() const { return m_useFullItemUv; }
    void setUseFullItemUv(bool value);

    QRectF sampleRect() const { return m_sampleRect; }
    void setSampleRect(const QRectF &rect);

    QColor surfaceColor() const { return m_surfaceColor; }
    void setSurfaceColor(const QColor &color);

    QColor tintColor() const { return m_tintColor; }
    void setTintColor(const QColor &color);

    QColor highlightColor() const { return m_highlightColor; }
    void setHighlightColor(const QColor &color);

    qreal radius() const { return m_radius; }
    void setRadius(qreal value);

    bool isLight() const { return m_isLight; }
    void setIsLight(bool value);

    qreal sheenStrength() const { return m_sheenStrength; }
    void setSheenStrength(qreal value);

    qreal topRimOpacity() const { return m_topRimOpacity; }
    void setTopRimOpacity(qreal value);

    qreal saturationBoost() const { return m_saturationBoost; }
    void setSaturationBoost(qreal value);

    qreal refractionStrength() const { return m_refractionStrength; }
    void setRefractionStrength(qreal value);

    qreal dispersionStrength() const { return m_dispersionStrength; }
    void setDispersionStrength(qreal value);

    bool showBorder() const { return m_showBorder; }
    void setShowBorder(bool value);

    qreal borderWidth() const { return m_borderWidth; }
    void setBorderWidth(qreal value);

    qreal lightX() const { return m_lightX; }
    void setLightX(qreal value);

    qreal lightY() const { return m_lightY; }
    void setLightY(qreal value);

    bool pointerInside() const { return m_pointerInside; }
    void setPointerInside(bool value);

    qreal velocityX() const { return m_velocityX; }
    void setVelocityX(qreal value);

    qreal velocityY() const { return m_velocityY; }
    void setVelocityY(qreal value);

    qreal liquidPulse() const { return m_liquidPulse; }
    void setLiquidPulse(qreal value);

    qreal rippleOriginX() const { return m_rippleOriginX; }
    void setRippleOriginX(qreal value);

    qreal rippleOriginY() const { return m_rippleOriginY; }
    void setRippleOriginY(qreal value);

    qreal rippleProgress() const { return m_rippleProgress; }
    void setRippleProgress(qreal value);

    qreal rippleStrength() const { return m_rippleStrength; }
    void setRippleStrength(qreal value);

signals:
    void backdropItemChanged();
    void useFullItemUvChanged();
    void sampleRectChanged();
    void surfaceColorChanged();
    void tintColorChanged();
    void highlightColorChanged();
    void radiusChanged();
    void isLightChanged();
    void sheenStrengthChanged();
    void topRimOpacityChanged();
    void saturationBoostChanged();
    void refractionStrengthChanged();
    void dispersionStrengthChanged();
    void showBorderChanged();
    void borderWidthChanged();
    void lightXChanged();
    void lightYChanged();
    void pointerInsideChanged();
    void velocityXChanged();
    void velocityYChanged();
    void liquidPulseChanged();
    void rippleOriginXChanged();
    void rippleOriginYChanged();
    void rippleProgressChanged();
    void rippleStrengthChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private slots:
    void onBackdropRetry();

private:
    QPointer<QQuickItem> m_backdropItem;
    bool m_useFullItemUv = false;
    QRectF m_sampleRect{0.0, 0.0, 1.0, 1.0};
    QColor m_surfaceColor{24, 24, 27, 132};
    QColor m_tintColor{0, 0, 0, 0};
    QColor m_highlightColor{255, 255, 255, 255};
    qreal m_radius = 12.0;
    bool m_isLight = false;
    qreal m_sheenStrength = 1.0;
    qreal m_topRimOpacity = 0.46;
    qreal m_saturationBoost = 0.30;
    qreal m_refractionStrength = 1.0;
    qreal m_dispersionStrength = 1.0;
    bool m_showBorder = true;
    qreal m_borderWidth = 1.0;
    qreal m_lightX = 0.22;
    qreal m_lightY = 0.14;
    bool m_pointerInside = false;
    qreal m_velocityX = 0.0;
    qreal m_velocityY = 0.0;
    qreal m_liquidPulse = 0.0;
    qreal m_rippleOriginX = 0.5;
    qreal m_rippleOriginY = 0.5;
    qreal m_rippleProgress = 0.0;
    qreal m_rippleStrength = 0.0;
    int m_backdropRetries = 0;
    bool m_retryScheduled = false;
};
