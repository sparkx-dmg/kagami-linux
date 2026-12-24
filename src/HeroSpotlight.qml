import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes

Item {
    id: hero
    property var items: []
    property bool activeWindow: true
    property bool rightToLeft: false
    property bool glassEffects: true
    property bool isLight: theme.light
    property color surfaceColor: theme.background
    property color accentColor: theme.accent
    property color accentFgColor: theme.accentForeground
    property color fgColor: theme.foreground
    property color borderColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.72)
    property color highlightColor: Qt.rgba(1, 1, 1, 0.24)
    property int cardRadius: 22
    property Item backdropItem: null

    signal openAnime(int anilistId)
    signal openAnimeFrom(int anilistId, Item sourceItem)
    signal toggleLibrary(int anilistId)
    signal activeArtworkChanged(string url)

    readonly property int heroRadius: Math.min(24, Math.max(18, hero.cardRadius))
    readonly property bool useMultiEffect: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
    property int currentIndex: 0
    readonly property int featuredCount: Math.min(5, items ? items.length : 0)
    readonly property var currentItem: (featuredCount > 0 && currentIndex >= 0 && currentIndex < featuredCount)
        ? items[currentIndex]
        : ({})
    readonly property bool inLibrary: !!(currentItem && currentItem.inLibrary)
    readonly property bool hovered: heroHover.hovered

    readonly property string targetBanner: (currentItem.localBannerUrl || currentItem.localCoverUrl) || ""
    property bool useSlotA: true
    property string slotASource: ""
    property string slotBSource: ""
    property real driftScale: 1.0
    property real parallaxX: 0.0
    property int lastIndex: 0
    property bool contentReady: false

    implicitHeight: width >= 760 ? 364 : 336

    // Release hidden backdrop slot texture promptly after crossfade finishes to halve RAM usage.
    Timer {
        id: slotReleaseTimer
        interval: 480
        onTriggered: {
            if (hero.useSlotA)
                hero.slotBSource = ""
            else
                hero.slotASource = ""
        }
    }

    onTargetBannerChanged: {
        hero.activeArtworkChanged(targetBanner)
        if (targetBanner === (useSlotA ? slotASource : slotBSource))
            return
        if (useSlotA) {
            slotBSource = targetBanner
            useSlotA = false
        } else {
            slotASource = targetBanner
            useSlotA = true
        }
        driftScale = 1.0
        slotReleaseTimer.restart()
    }

    onCurrentIndexChanged: {
        if (!hero.contentReady || currentIndex === hero.lastIndex) {
            hero.lastIndex = currentIndex
            return
        }
        const dir = hero.rightToLeft ? -1 : 1
        const forward = (currentIndex > hero.lastIndex && !(hero.lastIndex === 0 && currentIndex === hero.featuredCount - 1))
            || (hero.lastIndex === hero.featuredCount - 1 && currentIndex === 0)
        hero.lastIndex = currentIndex
        textSlideTranslate.x = (forward ? 22 : -22) * dir
        heroTextCol.opacity = 0.0
        hero.parallaxX = (forward ? 18 : -18) * dir
        heroParallaxAnim.restart()
        heroTextAnim.restart()
    }

    NumberAnimation {
        id: heroParallaxAnim
        target: hero
        property: "parallaxX"
        to: 0.0
        duration: 520
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0]
    }

    Component.onCompleted: {
        slotASource = targetBanner
        useSlotA = true
        lastIndex = currentIndex
        contentReady = true
        if (targetBanner !== "")
            hero.activeArtworkChanged(targetBanner)
    }

    onFeaturedCountChanged: {
        if (currentIndex >= featuredCount)
            currentIndex = 0
    }

    HoverHandler { id: heroHover }

    Timer {
        interval: 8500
        repeat: true
        running: hero.activeWindow && hero.visible && hero.featuredCount > 1 && !hero.hovered
        onTriggered: hero.currentIndex = (hero.currentIndex + 1) % hero.featuredCount
    }

        // Subtle Apple TV+ Ken-Burns drift (pauses cleanly when inactive or hovered)
        SequentialAnimation on driftScale {
            running: hero.activeWindow && hero.visible && !hero.hovered && hero.targetBanner !== ""
            loops: Animation.Infinite
            NumberAnimation { from: 1.0; to: 1.04; duration: 10000; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.04; to: 1.0; duration: 10000; easing.type: Easing.InOutSine }
        }

    // Dual-layer analytical Gaussian Apple gallery shadows (huashu-design spec)
    RectangularShadow {
        anchors.fill: parent
        visible: hero.useMultiEffect
        radius: hero.heroRadius
        offset: Qt.vector2d(0, 18)
        blur: 48
        spread: -16
        color: Qt.rgba(0, 0, 0, hero.isLight ? 0.18 : 0.46)
    }

    RectangularShadow {
        anchors.fill: parent
        visible: hero.useMultiEffect
        radius: hero.heroRadius
        offset: Qt.vector2d(0, 5)
        blur: 16
        spread: -6
        color: Qt.rgba(0, 0, 0, hero.isLight ? 0.10 : 0.26)
    }

    // Full-bleed showcase media layer: squircle-matched MultiEffect mask on GPU, direct render on software backend
    Item {
        id: heroMedia
        anchors.fill: parent
        visible: !hero.useMultiEffect
        clip: true
        layer.enabled: hero.useMultiEffect
        layer.smooth: true

        Rectangle {
            anchors.fill: parent
            radius: hero.useMultiEffect ? 0 : hero.heroRadius
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#141418" }
                GradientStop { position: 1.0; color: "#0b0b0e" }
            }
        }

        Image {
            id: bgA
            anchors.fill: parent
            source: hero.slotASource
            sourceSize.width: 1120
            sourceSize.height: 480
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectCrop
            scale: hero.driftScale + (Math.abs(hero.parallaxX) > 0.1 ? 0.04 : 0.0)
            transform: Translate { x: hero.parallaxX }
            transformOrigin: Item.Center
            opacity: (hero.useSlotA && status === Image.Ready) ? 1.0 : 0.0
            Behavior on opacity { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
        }

        Image {
            id: bgB
            anchors.fill: parent
            source: hero.slotBSource
            sourceSize.width: 1120
            sourceSize.height: 480
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectCrop
            scale: hero.driftScale + (Math.abs(hero.parallaxX) > 0.1 ? 0.04 : 0.0)
            transform: Translate { x: hero.parallaxX }
            transformOrigin: Item.Center
            opacity: (!hero.useSlotA && status === Image.Ready) ? 1.0 : 0.0
            Behavior on opacity { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
        }

        // Apple TV+ directional horizontal scrim (crisp left reading zone, vivid open artwork right)
        Rectangle {
            anchors.fill: parent
            radius: hero.useMultiEffect ? 0 : hero.heroRadius
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: hero.rightToLeft ? 1.0 : 0.0; color: Qt.rgba(0.02, 0.02, 0.03, 0.84) }
                GradientStop { position: hero.rightToLeft ? 0.62 : 0.38; color: Qt.rgba(0.02, 0.02, 0.03, 0.42) }
                GradientStop { position: hero.rightToLeft ? 0.25 : 0.75; color: Qt.rgba(0.02, 0.02, 0.03, 0.04) }
                GradientStop { position: hero.rightToLeft ? 0.0 : 1.0; color: "transparent" }
            }
        }

        // Bottom atmospheric scrim for crisp bottom-left typography
        Rectangle {
            anchors.fill: parent
            radius: hero.useMultiEffect ? 0 : hero.heroRadius
            gradient: Gradient {
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 0.48; color: Qt.rgba(0.02, 0.02, 0.03, 0.08) }
                GradientStop { position: 0.80; color: Qt.rgba(0.02, 0.02, 0.03, 0.62) }
                GradientStop { position: 1.0; color: Qt.rgba(0.02, 0.02, 0.03, 0.88) }
            }
        }
    }

    // Squircle mask matching the Fresnel bevel path to the sub-pixel (fixes corner bleed).
    Item {
        id: heroMask
        anchors.fill: parent
        visible: false
        layer.enabled: hero.useMultiEffect
        layer.smooth: true

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            antialiasing: true
            ShapePath {
                fillColor: "#ffffff"
                strokeWidth: 0
                strokeColor: "transparent"
                PathSvg { path: heroBevelHelper.roundedRectPath(hero.width, hero.height, hero.heroRadius, 0) }
            }
        }
    }

    MultiEffect {
        anchors.fill: parent
        visible: hero.useMultiEffect
        autoPaddingEnabled: false
        source: hero.useMultiEffect ? heroMedia : null
        maskEnabled: true
        maskSource: hero.useMultiEffect ? heroMask : null
        maskThresholdMin: 0.45
        maskSpreadAtMin: 0.08
    }

    // Bottom-left Apple TV+ typographic stack
    ColumnLayout {
        id: heroTextCol
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.leftMargin: hero.width >= 760 ? 34 : 22
        anchors.rightMargin: hero.width >= 760 ? 120 : 22
        anchors.bottomMargin: hero.width >= 760 ? 28 : 22
        spacing: 9
        transform: Translate { id: textSlideTranslate }

        ParallelAnimation {
            id: heroTextAnim
            NumberAnimation {
                target: heroTextCol
                property: "opacity"
                to: 1.0
                duration: 280
                easing.type: Easing.OutQuint
            }
            NumberAnimation {
                target: textSlideTranslate
                property: "x"
                to: 0
                duration: 300
                easing.type: Easing.OutQuint
            }
        }

        // Calm uppercase eyebrow
        Label {
            text: qsTr("Featured #%1").arg(hero.currentIndex + 1)
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 1.2
            color: Qt.rgba(1, 1, 1, 0.72)
            horizontalAlignment: Text.AlignLeft
        }

        // Crisp display title
        Label {
            Layout.fillWidth: true
            Layout.maximumWidth: 560
            text: hero.currentItem.displayTitle || ""
            font.pixelSize: hero.width >= 760 ? 32 : 23
            font.weight: Font.DemiBold
            font.letterSpacing: -0.7
            color: "#ffffff"
            maximumLineCount: 2
            wrapMode: Text.WordWrap
            elide: Text.ElideRight
            lineHeight: 1.08
            horizontalAlignment: Text.AlignLeft
        }

        // Single calm dot-separated metadata line
        RowLayout {
            Layout.fillWidth: true
            spacing: 7

            Label {
                visible: !!(hero.currentItem.seasonYear > 0)
                text: String(hero.currentItem.seasonYear || "")
                font.pixelSize: 12
                font.weight: Font.Medium
                color: Qt.rgba(1, 1, 1, 0.80)
            }

            Label {
                visible: !!(hero.currentItem.seasonYear > 0 && hero.currentItem.episodes > 0)
                text: "·"
                font.pixelSize: 12
                color: Qt.rgba(1, 1, 1, 0.45)
            }

            Label {
                visible: !!(hero.currentItem.episodes > 0)
                text: qsTr("%1 episodes").arg(hero.currentItem.episodes || 0)
                font.pixelSize: 12
                font.weight: Font.Medium
                color: Qt.rgba(1, 1, 1, 0.80)
            }

            Label {
                visible: !!((hero.currentItem.seasonYear > 0 || hero.currentItem.episodes > 0) && hero.currentItem.format)
                text: "·"
                font.pixelSize: 12
                color: Qt.rgba(1, 1, 1, 0.45)
            }

            Label {
                visible: !!(hero.currentItem.format)
                text: hero.currentItem.format || ""
                font.pixelSize: 12
                font.weight: Font.Medium
                color: Qt.rgba(1, 1, 1, 0.80)
            }

            Label {
                visible: !!((hero.currentItem.seasonYear > 0 || hero.currentItem.episodes > 0 || hero.currentItem.format) && hero.currentItem.averageScore > 0)
                text: "·"
                font.pixelSize: 12
                color: Qt.rgba(1, 1, 1, 0.45)
            }

            RowLayout {
                visible: !!(hero.currentItem.averageScore > 0)
                spacing: 4

                AppIcon {
                    name: "star"
                    filled: true
                    Layout.preferredWidth: 11
                    Layout.preferredHeight: 11
                    color: Qt.rgba(1, 1, 1, 0.88)
                }

                Label {
                    text: qsTr("Score %1").arg(((hero.currentItem.averageScore || 0) / 10.0).toLocaleString(Qt.locale(), 'f', 1))
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: "#ffffff"
                }
            }

            Item { Layout.fillWidth: true }
        }

        // Concise 2-line synopsis
        Label {
            Layout.fillWidth: true
            Layout.maximumWidth: 520
            text: hero.currentItem.synopsis || ""
            visible: text.length > 0
            font.pixelSize: 13
            lineHeight: 1.38
            color: Qt.rgba(1, 1, 1, 0.72)
            maximumLineCount: 2
            wrapMode: Text.WordWrap
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignLeft
        }

        // Capsule action buttons
        RowLayout {
            Layout.topMargin: 6
            spacing: 10

            Button {
                id: watchDetailsBtn
                text: qsTr("Watch & details")
                focusPolicy: Qt.NoFocus
                leftPadding: 20
                rightPadding: 20
                topPadding: 9
                bottomPadding: 9
                scale: watchDetailsBtn.pressed ? 0.96 : 1.0
                Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
                onClicked: {
                    if (hero.currentItem.anilistId) {
                        hero.openAnimeFrom(hero.currentItem.anilistId, hero)
                        hero.openAnime(hero.currentItem.anilistId)
                    }
                }
                background: Item {
                    z: 0
                    implicitWidth: 146
                    implicitHeight: 40

                    RectangularShadow {
                        anchors.fill: parent
                        visible: hero.useMultiEffect
                        radius: 20
                        offset: Qt.vector2d(0, 4)
                        blur: 14
                        spread: -4
                        color: Qt.rgba(0, 0, 0, 0.30)
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: 20
                        color: watchDetailsBtn.down
                            ? "#dcdce0"
                            : (watchDetailsBtn.hovered ? "#f2f2f5" : "#ffffff")
                        Behavior on color { ColorAnimation { duration: 140 } }
                    }
                }
                contentItem: RowLayout {
                    z: 1
                    spacing: 7
                    Item { Layout.fillWidth: true }
                    AppIcon {
                        name: "play"
                        filled: true
                        Layout.preferredWidth: 12
                        Layout.preferredHeight: 12
                        color: "#0b0b0e"
                    }
                    Label {
                        text: watchDetailsBtn.text
                        font.weight: Font.DemiBold
                        font.pixelSize: 13
                        color: "#0b0b0e"
                    }
                    Item { Layout.fillWidth: true }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }

            Button {
                id: heroLibBtn
                text: hero.inLibrary ? qsTr("In library") : qsTr("Add to library")
                focusPolicy: Qt.NoFocus
                leftPadding: 18
                rightPadding: 18
                topPadding: 9
                bottomPadding: 9
                scale: heroLibBtn.pressed ? 0.96 : 1.0
                Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
                onClicked: {
                    if (hero.currentItem.anilistId)
                        hero.toggleLibrary(hero.currentItem.anilistId)
                }
                background: GlassSurface {
                    z: 0
                    implicitWidth: 128
                    implicitHeight: 40
                    radius: 20
                    glassEnabled: hero.glassEffects
                    isLight: false
                    backdropItem: null
                    interactive: true
                    surfaceColor: heroLibBtn.hovered ? "#2c2c32" : "#0e0e12"
                    fillOpacity: heroLibBtn.hovered ? 0.72 : 0.58
                    borderColor: hero.inLibrary ? Qt.rgba(1, 1, 1, 0.46) : Qt.rgba(1, 1, 1, 0.28)
                    highlightColor: Qt.rgba(1, 1, 1, 0.40)
                }
                contentItem: RowLayout {
                    z: 1
                    spacing: 6
                    Item { Layout.fillWidth: true }
                    AppIcon {
                        name: hero.inLibrary ? "check" : "bookmark"
                        filled: hero.inLibrary
                        Layout.preferredWidth: 12
                        Layout.preferredHeight: 12
                        color: "#ffffff"
                    }
                    Label {
                        text: heroLibBtn.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: "#ffffff"
                    }
                    Item { Layout.fillWidth: true }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
    }

    // Refined minimalist dot indicator at bottom-right
    RowLayout {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: hero.width >= 760 ? 30 : 20
        anchors.bottomMargin: 30
        visible: hero.featuredCount > 1
        spacing: 6

        Repeater {
            model: hero.featuredCount
            delegate: Rectangle {
                required property int index
                readonly property bool active: index === hero.currentIndex
                Layout.preferredWidth: active ? 20 : 6
                Layout.preferredHeight: 6
                radius: 3
                color: active ? "#ffffff" : Qt.rgba(1, 1, 1, 0.34)

                Behavior on Layout.preferredWidth { SpringAnimation { spring: 5.0; damping: 0.36; mass: 0.72 } }
                Behavior on color { ColorAnimation { duration: 160 } }

                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -6
                    cursorShape: Qt.PointingHandCursor
                    onClicked: hero.currentIndex = index
                }
            }
        }
    }

    // Edge-docked delicate glass prev/next circles (fade in cleanly on hover)
    Rectangle {
        visible: hero.featuredCount > 1
        anchors.left: parent.left
        anchors.leftMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        width: 36
        height: 36
        radius: 18
        opacity: hero.hovered ? 1.0 : 0.0
        scale: prevMouse.pressed ? 0.90 : 1.0
        color: prevMouse.containsMouse
            ? Qt.rgba(1, 1, 1, 0.24)
            : Qt.rgba(0.08, 0.08, 0.10, 0.46)
        border.color: Qt.rgba(1, 1, 1, 0.26)
        border.width: 1
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
        Behavior on color { ColorAnimation { duration: 120 } }

        AppIcon {
            anchors.centerIn: parent
            name: hero.rightToLeft ? "chevronRight" : "chevronLeft"
            width: 15
            height: 15
            color: "#ffffff"
        }

        MouseArea {
            id: prevMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: hero.hovered
            cursorShape: Qt.PointingHandCursor
            onClicked: hero.currentIndex = (hero.currentIndex - 1 + hero.featuredCount) % hero.featuredCount
        }
    }

    Rectangle {
        visible: hero.featuredCount > 1
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        width: 36
        height: 36
        radius: 18
        opacity: hero.hovered ? 1.0 : 0.0
        scale: nextMouse.pressed ? 0.90 : 1.0
        color: nextMouse.containsMouse
            ? Qt.rgba(1, 1, 1, 0.24)
            : Qt.rgba(0.08, 0.08, 0.10, 0.46)
        border.color: Qt.rgba(1, 1, 1, 0.26)
        border.width: 1
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
        Behavior on color { ColorAnimation { duration: 120 } }

        AppIcon {
            anchors.centerIn: parent
            name: hero.rightToLeft ? "chevronLeft" : "chevronRight"
            width: 15
            height: 15
            color: "#ffffff"
        }

        MouseArea {
            id: nextMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: hero.hovered
            cursorShape: Qt.PointingHandCursor
            onClicked: hero.currentIndex = (hero.currentIndex + 1) % hero.featuredCount
        }
    }

    // Continuous Fresnel specular glass bevel wrapping smoothly around all 4 corners
    // (delegates to shared GlassSurface corner geometry via lightweight GlassSurface bevel helper)
    Shape {
        z: 4
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        antialiasing: true
        visible: hero.width > 2 && hero.height > 2

        ShapePath {
            fillColor: "transparent"
            strokeWidth: 1.2
            strokeGradient: LinearGradient {
                x1: 0; y1: 0
                x2: hero.width; y2: hero.height
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, hero.isLight ? 0.42 : 0.36) }
                GradientStop { position: 0.32; color: Qt.rgba(1, 1, 1, 0.14) }
                GradientStop { position: 0.65; color: Qt.rgba(1, 1, 1, 0.05) }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.18) }
            }
            PathSvg {
                path: heroBevelHelper.roundedRectPath(hero.width, hero.height, hero.heroRadius, 0.8)
            }
        }
        // Subtle outer silhouette hairline matching the squircle mask exactly
        ShapePath {
            fillColor: "transparent"
            strokeWidth: 1.0
            strokeColor: hero.isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.10)
            PathSvg {
                path: heroBevelHelper.roundedRectPath(hero.width, hero.height, hero.heroRadius, 0.5)
            }
        }
    }

    GlassSurface {
        id: heroBevelHelper
        visible: false
        glassEnabled: false
    }
}
