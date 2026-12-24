import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import QtQuick.Window
import Kagami 1.0

// Real optical Liquid Glass surface (Apple iOS 26/27 physics).
// - On OpenGL: renders directly inside Qt Quick's render pass via LiquidGlassItem
//   (QSGRenderNode + GLSL fragment shader, zero per-instance FBOs, single shared shader):
//     * Continuous-curvature SDF squircle / capsule geometry & central-difference normal
//     * Convex thick-glass meniscus UV refraction sampling live backdrop pixels
//     * Restrained crown-glass RGB chromatic dispersion along curved bevel rims
//     * 3D Schlick Fresnel rim reflection + inner glass thickness caustic ribbon
//     * Subtle center micro-frosted diffusion + luminance-preserving vibrancy boost
//     * Volume-preserving spring-mass jelly squish, velocity tilt & expanding tap ripple
// - On Software/offscreen backends: clean lightweight QML fallback (zero warnings).
Rectangle {
    id: glass
    property bool glassEnabled: true
    property bool isLight: false
    property color surfaceColor: isLight ? "#ffffff" : "#18181b"
    property color borderColor: isLight ? Qt.rgba(0, 0, 0, 0.09) : Qt.rgba(1, 1, 1, 0.13)
    property color tintColor: "transparent"
    property color highlightColor: "#ffffff"
    property real sheenStrength: 1.0
    property real topRimOpacity: isLight ? 0.72 : 0.30
    property real fillOpacity: glassEnabled
        ? (glass.hasLiveBlur
            ? (isLight ? 0.54 : 0.38)
            : (isLight ? 0.74 : 0.56))
        : 1.0

    // Optional live GPU backdrop (e.g. sharedBackdropSource ShaderEffectSource or MultiEffect)
    property Item backdropItem: null
    property real saturationBoost: 0.30
    // Set true for floating chrome/sheets/sidebars/widgets to cast true Gaussian elevation shadow
    property bool elevated: false
    // Set true for interactive glass cards/pills so specular glint tracks cursor & reacts on tap
    property bool interactive: false
    property bool clipContent: true

    // Opt-in real optical & liquid physics API (all defaults are neutral / backwards-compatible)
    property real refractionStrength: 1.0
    property real dispersionStrength: 1.0
    property real squishX: 1.0
    property real squishY: 1.0
    property real velocityX: 0.0
    property real velocityY: 0.0
    property real liquidPulse: 0.0
    property real rippleOriginX: 0.5
    property real rippleOriginY: 0.5
    property real rippleProgress: 0.0
    property real rippleStrength: 0.0
    property bool liquidRippleEnabled: false

    // Normalized cursor light coordinates (0..1) animated by damped harmonic springs
    property real lightX: 0.22
    property real lightY: 0.14
    property bool pointerInside: false

    default property alias content: inner.data

    readonly property bool gpuEffectsAvailable: glass.GraphicsInfo.api !== GraphicsInfo.Software
        && glass.GraphicsInfo.api !== GraphicsInfo.Unknown

    readonly property bool hasOpenGLGlass: glass.glassEnabled
        && glass.GraphicsInfo.api === GraphicsInfo.OpenGL
        && glass.width > 1
        && glass.height > 1

    readonly property bool hasLiveBlur: glass.glassEnabled
        && glass.gpuEffectsAvailable
        && glass.backdropItem !== null
        && glass.visible
        && glass.width > 1
        && glass.height > 1

    readonly property bool directBackdropAvailable: glass.hasLiveBlur
        && glass.backdropItem !== null
        && liquidShader.isTextureProviderItem(glass.backdropItem)

    readonly property real userGlassOpacity: glass.glassEnabled
        ? ((typeof backend !== "undefined" && backend && backend.glassOpacity !== undefined)
            ? Math.max(0.10, Math.min(0.95, backend.glassOpacity))
            : 0.42)
        : 1.0
    // Scale around default 0.42 so every surface preserves its relative contrast ratio
    // across the full slider range (airy crystal at 10% -> dense frosted at 95%).
    readonly property real effectiveFillOpacity: glass.glassEnabled
        ? Math.max(0.06, Math.min(0.96, glass.fillOpacity * (glass.userGlassOpacity / 0.42)))
        : 1.0

    readonly property real safeRadius: Math.max(0, Math.min(glass.radius, Math.min(Math.max(0, glass.width), Math.max(0, glass.height)) * 0.5))
    readonly property bool showBorder: glass.border.width > 0
    readonly property color effectiveFill: glass.glassEnabled
        ? Qt.rgba(glass.surfaceColor.r, glass.surfaceColor.g, glass.surfaceColor.b, glass.effectiveFillOpacity)
        : glass.surfaceColor
    readonly property color outerHairline: glass.glassEnabled
        ? (glass.isLight ? Qt.rgba(20/255, 20/255, 22/255, 0.068) : Qt.rgba(0, 0, 0, 0.28))
        : glass.borderColor

    // Root Rectangle acts as sizing/border-width API holder only; layers paint in strict z-order.
    color: "transparent"
    border.width: 1
    border.color: "transparent"
    clip: false

    // Volume-preserving jelly deformation transform (identity when squishX === squishY === 1).
    transform: Scale {
        origin.x: glass.width * 0.5
        origin.y: glass.height * 0.5
        xScale: glass.squishX
        yScale: glass.squishY
    }

    Behavior on lightX {
        enabled: glass.interactive
        SpringAnimation { spring: 3.4; damping: 0.52; mass: 0.78 }
    }
    Behavior on lightY {
        enabled: glass.interactive
        SpringAnimation { spring: 3.4; damping: 0.52; mass: 0.78 }
    }
    Behavior on squishX {
        SpringAnimation { spring: 4.8; damping: 0.38; mass: 0.72 }
    }
    Behavior on squishY {
        SpringAnimation { spring: 4.8; damping: 0.38; mass: 0.72 }
    }
    Behavior on velocityX {
        SpringAnimation { spring: 4.0; damping: 0.50; mass: 0.82 }
    }
    Behavior on velocityY {
        SpringAnimation { spring: 4.0; damping: 0.50; mass: 0.82 }
    }

    NumberAnimation {
        id: pulseDecayAnim
        target: glass
        property: "liquidPulse"
        to: 0.0
        duration: 540
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0]
    }

    Timer {
        id: squishReturnTimer
        interval: 95
        repeat: false
        onTriggered: {
            glass.squishX = 1.0
            glass.squishY = 1.0
            glass.velocityX = 0.0
            glass.velocityY = 0.0
        }
    }

    ParallelAnimation {
        id: rippleAnim
        NumberAnimation {
            target: glass
            property: "rippleProgress"
            from: 0.0
            to: 1.0
            duration: 660
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.20, 0.90, 0.32, 1.0, 1.0, 1.0]
        }
        NumberAnimation {
            target: glass
            property: "rippleStrength"
            from: 0.52
            to: 0.0
            duration: 660
            easing.type: Easing.OutCubic
        }
    }

    // Trigger an expanding optical refractive ripple across the glass surface.
    function triggerRipple(normX, normY) {
        if (!glass.glassEnabled)
            return
        glass.rippleOriginX = (normX === undefined) ? glass.lightX : Math.max(0.0, Math.min(1.0, normX))
        glass.rippleOriginY = (normY === undefined) ? glass.lightY : Math.max(0.0, Math.min(1.0, normY))
        rippleAnim.restart()
    }

    // Trigger a damped spring-mass volume-preserving liquid squish + caustic pulse.
    function triggerLiquidImpulse(vx, vy, strength) {
        if (!glass.glassEnabled)
            return
        const s = (strength === undefined) ? 1.0 : Math.max(0.0, Math.min(1.5, strength))
        const dx = (vx === undefined) ? 0.0 : Math.max(-40.0, Math.min(40.0, vx))
        const dy = (vy === undefined) ? 0.0 : Math.max(-40.0, Math.min(40.0, vy))
        const mag = Math.min(1.0, Math.hypot(dx, dy) / 24.0)
        const stretch = 0.045 * s * (0.45 + 0.55 * mag)

        // Stretch along dominant motion direction while keeping scaleX * scaleY ≈ 1.0.
        if (Math.abs(dx) >= Math.abs(dy)) {
            const sx = 1.0 + stretch
            glass.squishX = sx
            glass.squishY = 1.0 / sx
        } else {
            const sy = 1.0 + stretch
            glass.squishY = sy
            glass.squishX = 1.0 / sy
        }

        glass.velocityX = dx * s
        glass.velocityY = dy * s
        glass.liquidPulse = Math.min(1.0, 0.55 * s + 0.35 * mag)
        pulseDecayAnim.restart()
        squishReturnTimer.restart()
    }

    // Passive pointer tracker for liquid specular refraction glint (never steals clicks!)
    property real _lastHoverX: -1
    property real _lastHoverY: -1
    HoverHandler {
        enabled: glass.interactive && glass.glassEnabled
        onHoveredChanged: {
            glass.pointerInside = hovered
            if (!hovered) {
                glass.lightX = 0.22
                glass.lightY = 0.14
                glass._lastHoverX = -1
                glass._lastHoverY = -1
                glass.velocityX = 0.0
                glass.velocityY = 0.0
            }
        }
        onPointChanged: {
            if (hovered && glass.width > 1 && glass.height > 1) {
                const px = point.position.x
                const py = point.position.y
                if (glass._lastHoverX >= 0) {
                    glass.velocityX = Math.max(-28.0, Math.min(28.0, (px - glass._lastHoverX) * 0.65))
                    glass.velocityY = Math.max(-28.0, Math.min(28.0, (py - glass._lastHoverY) * 0.65))
                }
                glass._lastHoverX = px
                glass._lastHoverY = py
                glass.lightX = Math.max(0.0, Math.min(1.0, px / glass.width))
                glass.lightY = Math.max(0.0, Math.min(1.0, py / glass.height))
            }
        }
    }

    // Strictly passive press observer for opt-in tap ripple + micro-pulse (never grabs events!)
    PointHandler {
        enabled: (glass.interactive || glass.liquidRippleEnabled) && glass.glassEnabled && glass.hasOpenGLGlass
        acceptedButtons: Qt.LeftButton
        onActiveChanged: {
            if (active && glass.width > 1 && glass.height > 1) {
                const nx = Math.max(0.0, Math.min(1.0, point.position.x / glass.width))
                const ny = Math.max(0.0, Math.min(1.0, point.position.y / glass.height))
                glass.triggerRipple(nx, ny)
                glass.liquidPulse = Math.max(glass.liquidPulse, 0.42)
                pulseDecayAnim.restart()
            }
        }
    }

    // Window-space sample rect mapped into backdropItem's coordinate space.
    property rect sampleRect: Qt.rect(0, 0, 1, 1)

    function roundedRectPath(w, h, r, inset) {
        const x0 = inset
        const y0 = inset
        const cw = Math.max(0, w - inset * 2)
        const ch = Math.max(0, h - inset * 2)
        if (cw <= 0 || ch <= 0)
            return ""
        const cr = Math.max(0, Math.min(r - inset, Math.min(cw, ch) * 0.5))
        if (cr < 0.5) {
            return "M " + x0 + " " + y0
                 + " H " + (x0 + cw)
                 + " V " + (y0 + ch)
                 + " H " + x0 + " Z"
        }
        // Continuous squircle-pulled Bezier corner approximation (Apple HIG silhouette)
        const k = 0.60 * cr
        const x1 = x0 + cw
        const y1 = y0 + ch
        return "M " + (x0 + cr) + " " + y0
             + " H " + (x1 - cr)
             + " C " + (x1 - cr + k) + " " + y0 + " " + x1 + " " + (y0 + cr - k) + " " + x1 + " " + (y0 + cr)
             + " V " + (y1 - cr)
             + " C " + x1 + " " + (y1 - cr + k) + " " + (x1 - cr + k) + " " + y1 + " " + (x1 - cr) + " " + y1
             + " H " + (x0 + cr)
             + " C " + (x0 + cr - k) + " " + y1 + " " + x0 + " " + (y1 - cr + k) + " " + x0 + " " + (y1 - cr)
             + " V " + (y0 + cr)
             + " C " + x0 + " " + (y0 + cr - k) + " " + (x0 + cr - k) + " " + y0 + " " + (x0 + cr) + " " + y0
             + " Z"
    }

    function syncSampleRect() {
        if (!glass.hasLiveBlur || !glass.backdropItem)
            return
        const pt = glass.mapToItem(glass.backdropItem, 0, 0)
        const bw = glass.backdropItem.width
        const bh = glass.backdropItem.height
        const sx = Math.max(0, Math.min(Math.max(0, bw - 1), pt.x))
        const sy = Math.max(0, Math.min(Math.max(0, bh - 1), pt.y))
        const sw = Math.max(1, Math.min(bw - sx, glass.width))
        const sh = Math.max(1, Math.min(bh - sy, glass.height))
        if (Math.abs(glass.sampleRect.x - sx) > 0.25
            || Math.abs(glass.sampleRect.y - sy) > 0.25
            || Math.abs(glass.sampleRect.width - sw) > 0.25
            || Math.abs(glass.sampleRect.height - sh) > 0.25) {
            glass.sampleRect = Qt.rect(sx, sy, sw, sh)
        }
    }

    Component.onCompleted: Qt.callLater(syncSampleRect)
    onXChanged: syncSampleRect()
    onYChanged: syncSampleRect()
    onWidthChanged: syncSampleRect()
    onHeightChanged: syncSampleRect()
    onVisibleChanged: { if (visible) Qt.callLater(syncSampleRect) }
    onBackdropItemChanged: Qt.callLater(syncSampleRect)
    onHasLiveBlurChanged: { if (hasLiveBlur) Qt.callLater(syncSampleRect) }

    Connections {
        target: glass.Window.window
        enabled: glass.hasLiveBlur
        function onWidthChanged() { Qt.callLater(glass.syncSampleRect) }
        function onHeightChanged() { Qt.callLater(glass.syncSampleRect) }
    }

    // ---- True analytical Gaussian Apple dual-layer shadow (huashu-design spec) ----
    Item {
        visible: glass.elevated && glass.glassEnabled && glass.gpuEffectsAvailable
        anchors.fill: parent
        z: -2

        RectangularShadow {
            anchors.fill: parent
            radius: glass.safeRadius
            offset: Qt.vector2d(0, glass.isLight ? 8 : 10)
            blur: glass.isLight ? 30 : 32
            spread: -10
            color: glass.isLight
                ? Qt.rgba(20/255, 20/255, 22/255, 0.08)
                : Qt.rgba(0, 0, 0, 0.24)
        }

        RectangularShadow {
            anchors.fill: parent
            radius: glass.safeRadius
            offset: Qt.vector2d(0, 2)
            blur: 10
            spread: -3
            color: glass.isLight
                ? Qt.rgba(20/255, 20/255, 22/255, 0.04)
                : Qt.rgba(0, 0, 0, 0.12)
        }
    }

    // ---- Adapter ShaderEffectSource ONLY when backdropItem is not already a texture provider (e.g. MultiEffect) ----
    Loader {
        id: backdropAdapterLoader
        anchors.fill: parent
        active: glass.hasOpenGLGlass && glass.hasLiveBlur && !glass.directBackdropAvailable
        sourceComponent: ShaderEffectSource {
            anchors.fill: parent
            sourceItem: glass.backdropItem
            live: glass.hasLiveBlur
            smooth: true
            hideSource: false
            visible: false
            sourceRect: glass.sampleRect
        }
    }

    // ---- REAL Optical OpenGL Liquid Glass shader node (single pass, zero per-instance FBOs) ----
    LiquidGlassItem {
        id: liquidShader
        anchors.fill: parent
        z: 1
        visible: glass.hasOpenGLGlass
        backdropItem: glass.hasLiveBlur
            ? (glass.directBackdropAvailable ? glass.backdropItem : backdropAdapterLoader.item)
            : null
        useFullItemUv: glass.hasLiveBlur && !glass.directBackdropAvailable
        sampleRect: glass.sampleRect
        surfaceColor: glass.effectiveFill
        tintColor: glass.tintColor
        highlightColor: glass.highlightColor
        radius: glass.safeRadius
        isLight: glass.isLight
        sheenStrength: glass.sheenStrength
        topRimOpacity: glass.topRimOpacity
        saturationBoost: glass.saturationBoost
        refractionStrength: glass.refractionStrength
        dispersionStrength: glass.dispersionStrength
        showBorder: glass.showBorder
        borderWidth: glass.border.width
        lightX: glass.interactive ? glass.lightX : 0.22
        lightY: glass.interactive ? glass.lightY : 0.14
        pointerInside: glass.pointerInside
        velocityX: glass.velocityX
        velocityY: glass.velocityY
        liquidPulse: glass.liquidPulse
        rippleOriginX: glass.rippleOriginX
        rippleOriginY: glass.rippleOriginY
        rippleProgress: glass.rippleProgress
        rippleStrength: glass.rippleStrength
    }

    // ---- Non-OpenGL / disabled-glass clean fallback (zero warnings on software offscreen tests) ----
    Rectangle {
        anchors.fill: parent
        radius: glass.safeRadius
        z: 1
        visible: !glass.hasOpenGLGlass
        color: glass.effectiveFill
        Behavior on color { ColorAnimation { duration: 220; easing.type: Easing.OutCubic } }
    }

    Rectangle {
        anchors.fill: parent
        radius: glass.safeRadius
        z: 1
        visible: !glass.hasOpenGLGlass && glass.glassEnabled && glass.tintColor.a > 0.001
        color: glass.tintColor
        Behavior on color { ColorAnimation { duration: 220; easing.type: Easing.OutCubic } }
    }

    Shape {
        anchors.fill: parent
        z: 2
        visible: !glass.hasOpenGLGlass && glass.glassEnabled && glass.sheenStrength > 0.01 && glass.width > 2 && glass.height > 2
        preferredRendererType: Shape.CurveRenderer
        antialiasing: true

        ShapePath {
            strokeWidth: 0
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: glass.width * (glass.interactive ? glass.lightX : 0.22)
                centerY: glass.height * (glass.interactive ? glass.lightY : 0.14)
                focalX: centerX
                focalY: centerY
                centerRadius: Math.max(glass.width, glass.height) * (glass.pointerInside ? 0.72 : 0.90)
                GradientStop {
                    position: 0.0
                    color: Qt.rgba(1, 1, 1,
                        (glass.isLight ? (glass.pointerInside ? 0.46 : 0.34) : (glass.pointerInside ? 0.14 : 0.075))
                        * glass.sheenStrength)
                }
                GradientStop {
                    position: 0.45
                    color: Qt.rgba(1, 1, 1,
                        (glass.isLight ? 0.10 : 0.018) * glass.sheenStrength)
                }
                GradientStop {
                    position: 1.0
                    color: "transparent"
                }
            }
            PathSvg { path: glass.roundedRectPath(glass.width, glass.height, glass.safeRadius, 0.5) }
        }
    }

    Shape {
        anchors.fill: parent
        z: 3
        visible: !glass.hasOpenGLGlass && glass.glassEnabled && glass.showBorder && glass.width > 4 && glass.height > 4
        preferredRendererType: Shape.CurveRenderer
        antialiasing: true

        ShapePath {
            fillColor: "transparent"
            strokeWidth: 1.0
            strokeGradient: LinearGradient {
                x1: 0; y1: 0
                x2: glass.width; y2: glass.height
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, glass.topRimOpacity) }
                GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, glass.isLight ? 0.22 : 0.05) }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, glass.isLight ? 0.62 : 0.18) }
            }
            PathSvg { path: glass.roundedRectPath(glass.width, glass.height, glass.safeRadius, 0.9) }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: glass.safeRadius
        z: 4
        visible: !glass.hasOpenGLGlass && glass.showBorder
        color: "transparent"
        border.width: glass.border.width
        border.color: glass.outerHairline
        Behavior on border.color { ColorAnimation { duration: 220; easing.type: Easing.OutCubic } }
    }

    // ---- Clipped content container ----
    Item {
        id: inner
        anchors.fill: parent
        z: 5
        clip: glass.clipContent
    }
}
