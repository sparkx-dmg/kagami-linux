import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Kagami 1.0

Item {
    id: playerPage
    objectName: "playerPage"
    property bool videoLoaded: false
    property bool playerFullscreen: false
    property bool controlsVisible: true
    property bool rightToLeft: false

    property bool glassEffects: true
    property bool isLight: theme.light
    property color bgColor: theme.background
    property color surfaceColor: theme.background
    property color chromeColor: theme.background
    property color hoverColor: theme.colors.selection
    property color accentColor: theme.accent
    property color accentFgColor: theme.accentForeground
    property color fgColor: theme.foreground
    property color borderColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.60)
    property color highlightColor: Qt.rgba(1, 1, 1, 0.24)
    property color dangerColor: theme.colors.red !== undefined ? theme.colors.red : "#ff453a"
    property color successColor: theme.colors.green !== undefined ? theme.colors.green : "#30d158"
    property int effRadius: theme.radius
    property Item backdropItem: null

    signal backRequested()
    signal toggleFullscreenRequested()
    signal revealControlsRequested()

    // Reusable frosted track selector pill + Menu (eliminates duplicate Audio/Subtitles QML)
    component TrackMenuPill: Button {
        id: trackBtn
        property string iconName: "waveform"
        property var tracks: []
        signal trackSelected(int trackId)

        visible: backend.playerPlaying && tracks && tracks.length > 0
        focusPolicy: Qt.NoFocus
        leftPadding: 12
        rightPadding: 12
        topPadding: 6
        bottomPadding: 6
        scale: trackBtn.pressed ? 0.95 : 1.0
        Behavior on scale { NumberAnimation { duration: 80 } }
        onClicked: { trackMenu.open(); playerPage.revealControlsRequested() }

        readonly property bool menuOpened: trackMenu.opened

        background: Rectangle {
            z: 0
            implicitWidth: trackBtn.iconName === "captions" ? 88 : 74
            implicitHeight: 32
            radius: 16
            color: trackMenu.opened || trackBtn.hovered ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.08)
            border.color: Qt.rgba(1, 1, 1, 0.12)
            border.width: 1
        }
        contentItem: RowLayout {
            z: 1
            spacing: 6
            Item { Layout.fillWidth: true }
            AppIcon {
                name: trackBtn.iconName
                Layout.preferredWidth: trackBtn.iconName === "captions" ? 14 : 13
                Layout.preferredHeight: trackBtn.iconName === "captions" ? 14 : 13
                color: "#f5f5f7"
            }
            Label {
                text: trackBtn.text
                font.pixelSize: 12
                font.weight: Font.Medium
                color: "#f5f5f7"
            }
            Item { Layout.fillWidth: true }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }

        Menu {
            id: trackMenu
            y: -height - 12
            padding: 5
            enter: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 140; easing.type: Easing.OutCubic }
                    NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 160; easing.type: Easing.OutQuint }
                }
            }
            exit: Transition {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 100; easing.type: Easing.InCubic }
            }
            background: GlassSurface {
                implicitWidth: 212
                radius: 14
                glassEnabled: playerPage.glassEffects
                isLight: false
                surfaceColor: "#161618"
                borderColor: Qt.rgba(1, 1, 1, 0.16)
                highlightColor: Qt.rgba(1, 1, 1, 0.24)
                fillOpacity: 0.88
            }
            Repeater {
                model: trackBtn.tracks
                delegate: MenuItem {
                    id: tItem
                    required property var modelData
                    text: (modelData && modelData.label) ? modelData.label : ""
                    onTriggered: trackBtn.trackSelected(modelData.id)
                    background: Rectangle {
                        radius: 8
                        color: tItem.highlighted ? Qt.rgba(1, 1, 1, 0.14) : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: 8
                        AppIcon {
                            name: "check"
                            Layout.preferredWidth: 13
                            Layout.preferredHeight: 13
                            color: "#f5f5f7"
                            visible: !!(tItem.modelData && tItem.modelData.selected)
                        }
                        Item {
                            Layout.preferredWidth: 13
                            visible: !(tItem.modelData && tItem.modelData.selected)
                        }
                        Label {
                            Layout.fillWidth: true
                            text: tItem.text
                            color: "#f5f5f7"
                            font.pixelSize: 12
                            font.weight: (tItem.modelData && tItem.modelData.selected) ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }

    readonly property bool videoActive: backend.playerPlaying && !backend.preparing
    readonly property bool menuOpen: audioBtn.menuOpened || subTrackBtn.menuOpened
    readonly property bool showChrome: !backend.playerPlaying || backend.playerPaused || backend.preparing || playerPage.controlsVisible || playerPage.menuOpen
    readonly property color hudSurface: playerPage.videoActive ? "#161618" : playerPage.surfaceColor
    readonly property color hudBorder: playerPage.videoActive ? Qt.rgba(1, 1, 1, 0.16) : playerPage.borderColor
    readonly property color hudFg: playerPage.videoActive ? "#f5f5f7" : playerPage.fgColor
    readonly property color hudSubtle: playerPage.videoActive ? Qt.rgba(245/255, 245/255, 247/255, 0.66) : playerPage.subtleColor

    function semanticColor(c) {
        return playerPage.isLight ? Qt.darker(c, 1.18) : c
    }

    onShowChromeChanged: {
        if (videoActive)
            backend.setPlayerSubtitleMarginY(showChrome ? 106 : 24)
    }
    onVideoActiveChanged: {
        if (videoActive)
            backend.setPlayerSubtitleMarginY(showChrome ? 106 : 24)
    }
    onVisibleChanged: {
        if (!visible)
            singleClickTimer.stop()
    }

    Rectangle {
        anchors.fill: parent
        color: playerPage.videoActive ? "#000000" : playerPage.bgColor
    }

    // Dimmed non-cached backdrop artwork when idle or preparing
    Image {
        anchors.fill: parent
        visible: !playerPage.videoActive && playerPage.visible
        source: (backend.currentAnime.localBannerUrl || backend.playerCoverUrl || backend.currentAnime.localCoverUrl) || ""
        sourceSize.width: 1280
        sourceSize.height: 720
        asynchronous: true
        cache: false
        fillMode: Image.PreserveAspectCrop
        opacity: status === Image.Ready ? (playerPage.isLight ? 0.16 : 0.24) : 0.0
    }

    Rectangle {
        anchors.fill: parent
        visible: !playerPage.videoActive
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(playerPage.bgColor.r, playerPage.bgColor.g, playerPage.bgColor.b, 0.56) }
            GradientStop { position: 0.68; color: Qt.rgba(playerPage.bgColor.r, playerPage.bgColor.g, playerPage.bgColor.b, 0.84) }
            GradientStop { position: 1.0; color: playerPage.bgColor }
        }
    }

    // Lazy-loaded upright embedded libmpv OpenGL surface (kept alive across page switches)
    Loader {
        id: videoLoader
        objectName: "videoLoader"
        anchors.fill: parent
        active: playerPage.videoLoaded
        visible: playerPage.videoActive
        sourceComponent: Component {
            MpvItem {
                objectName: "mpvItem"
                Component.onCompleted: backend.attachMpvItem(this)
            }
        }
    }

    // Idle / preparing Apple TV+ style presentation
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 520)
        spacing: 16
        visible: !playerPage.videoActive

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 168
            Layout.preferredHeight: 250
            radius: 14
            color: Qt.rgba(playerPage.fgColor.r, playerPage.fgColor.g, playerPage.fgColor.b, 0.05)
            clip: true

            AppIcon {
                anchors.centerIn: parent
                name: "film"
                width: 34
                height: 34
                strokeWidth: 1.4
                color: playerPage.subtleColor
                visible: nowPlayingCover.status !== Image.Ready
            }

            Image {
                id: nowPlayingCover
                anchors.fill: parent
                source: (backend.playerCoverUrl || backend.currentAnime.localCoverUrl) || ""
                sourceSize.width: 240
                sourceSize.height: 360
                asynchronous: true
                cache: true
                fillMode: Image.PreserveAspectCrop
            }

            Rectangle {
                anchors.fill: parent
                radius: 14
                color: "transparent"
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, playerPage.isLight ? 0.28 : 0.14)
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 8

            Item {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                visible: backend.preparing

                BusyIndicator {
                    anchors.centerIn: parent
                    width: 28
                    height: 28
                    padding: 0
                    scale: 0.54
                    running: playerPage.visible && backend.preparing
                }
            }

            Label {
                text: backend.preparing
                    ? (backend.preparingText !== "" ? backend.preparingText : qsTr("Preparing stream…"))
                    : qsTr("No video is currently playing.")
                font.pixelSize: 13
                font.weight: Font.Medium
                color: playerPage.subtleColor
            }
        }

        Label {
            Layout.fillWidth: true
            text: backend.preparingTitle !== ""
                ? backend.preparingTitle
                : (backend.playerTitle !== "" ? backend.playerTitle : qsTr("Player"))
            color: playerPage.fgColor
            font.pixelSize: 22
            font.bold: true
            font.letterSpacing: -0.4
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }

        ProgressBar {
            Layout.fillWidth: true
            Layout.maximumWidth: 280
            Layout.alignment: Qt.AlignHCenter
            visible: backend.preparing
            from: 0
            to: 1
            indeterminate: backend.preparingProgress <= 0.001
            value: backend.preparingProgress
        }
    }

    // Click / double-click / hover layer over live video
    Timer {
        id: singleClickTimer
        interval: 220
        onTriggered: {
            if (backend.playerPlaying) {
                if (backend.playerPaused)
                    backend.resumePlayer()
                else
                    backend.pausePlayer()
                playerPage.revealControlsRequested()
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        visible: playerPage.videoActive
        hoverEnabled: true
        cursorShape: playerPage.showChrome ? Qt.ArrowCursor : Qt.BlankCursor
        onPositionChanged: playerPage.revealControlsRequested()
        onClicked: singleClickTimer.restart()
        onDoubleClicked: {
            singleClickTimer.stop()
            playerPage.toggleFullscreenRequested()
        }
    }

    // Centered floating glass buffering pill
    GlassSurface {
        id: bufferingPill
        anchors.centerIn: parent
        readonly property bool shown: playerPage.visible && playerPage.videoActive && backend.playerBuffering
        opacity: shown ? 1.0 : 0.0
        visible: opacity > 0.01
        radius: 22
        glassEnabled: playerPage.glassEffects
        isLight: false
        surfaceColor: "#161618"
        borderColor: Qt.rgba(1, 1, 1, 0.18)
        highlightColor: Qt.rgba(1, 1, 1, 0.28)
        fillOpacity: 0.72
        width: bufRow.implicitWidth + 30
        height: 44
        z: 4
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        RowLayout {
            id: bufRow
            anchors.centerIn: parent
            spacing: 10

            Item {
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18

                BusyIndicator {
                    anchors.centerIn: parent
                    width: 28
                    height: 28
                    padding: 0
                    scale: 0.58
                    running: bufferingPill.shown
                }
            }

            Label {
                text: qsTr("Buffering…")
                color: "#f5f5f7"
                font.pixelSize: 13
                font.weight: Font.Medium
            }
        }
    }

    // Ultra-minimal Apple TV+ floating top HUD bar
    Item {
        id: playerTopBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 76
        z: 5
        opacity: playerPage.showChrome ? 1.0 : 0.0
        visible: opacity > 0.01

        transform: Translate {
            y: playerPage.showChrome ? 0 : -12
            Behavior on y { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        }

        Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        RowLayout {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 18
            anchors.leftMargin: 22
            anchors.rightMargin: 22
            spacing: 12

            // Circular frosted Back pill
            GlassSurface {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 38
                radius: 19
                glassEnabled: playerPage.glassEffects
                isLight: playerPage.videoActive ? false : playerPage.isLight
                surfaceColor: backMouse.containsMouse
                    ? (playerPage.videoActive ? "#2a2a2d" : playerPage.hoverColor)
                    : playerPage.hudSurface
                borderColor: playerPage.hudBorder
                highlightColor: playerPage.videoActive ? Qt.rgba(1, 1, 1, 0.28) : playerPage.highlightColor
                fillOpacity: playerPage.videoActive ? 0.62 : (playerPage.isLight ? 0.80 : 0.64)
                elevated: true
                backdropItem: playerPage.videoActive ? null : playerPage.backdropItem
                scale: backMouse.pressed ? 0.92 : 1.0
                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                AppIcon {
                    anchors.centerIn: parent
                    name: playerPage.rightToLeft ? "chevronRight" : "chevronLeft"
                    width: 16
                    height: 16
                    color: playerPage.hudFg
                }

                ToolTip.visible: backMouse.containsMouse
                ToolTip.delay: 450
                ToolTip.text: qsTr("Back")

                MouseArea {
                    id: backMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: playerPage.backRequested()
                }
            }

            Item { Layout.fillWidth: true }

            // Centered floating title pill over active video
            GlassSurface {
                Layout.maximumWidth: Math.max(220, playerPage.width - 220)
                Layout.preferredWidth: titleCol.implicitWidth + 32
                Layout.preferredHeight: 38
                visible: playerPage.videoActive
                radius: 19
                glassEnabled: playerPage.glassEffects
                isLight: false
                surfaceColor: "#161618"
                borderColor: Qt.rgba(1, 1, 1, 0.14)
                highlightColor: Qt.rgba(1, 1, 1, 0.24)
                fillOpacity: 0.58
                elevated: true
                ColumnLayout {
                    id: titleCol
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 32, implicitWidth)
                    spacing: 0

                    Label {
                        Layout.fillWidth: true
                        text: backend.playerTitle
                        color: "#f5f5f7"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.playerSubtitle !== ""
                        text: backend.playerSubtitle
                        color: Qt.rgba(245/255, 245/255, 247/255, 0.66)
                        font.pixelSize: 10
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }

            Item { Layout.fillWidth: true }

            // Circular frosted Fullscreen button
            GlassSurface {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 38
                radius: 19
                visible: playerPage.videoActive
                glassEnabled: playerPage.glassEffects
                isLight: false
                surfaceColor: fsMouse.containsMouse ? "#2a2a2d" : "#161618"
                borderColor: Qt.rgba(1, 1, 1, 0.16)
                highlightColor: Qt.rgba(1, 1, 1, 0.28)
                fillOpacity: 0.62
                elevated: true
                scale: fsMouse.pressed ? 0.92 : 1.0
                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                AppIcon {
                    anchors.centerIn: parent
                    name: playerPage.playerFullscreen ? "shrink" : "expand"
                    width: 15
                    height: 15
                    color: "#f5f5f7"
                }

                ToolTip.visible: fsMouse.containsMouse
                ToolTip.delay: 450
                ToolTip.text: playerPage.playerFullscreen ? qsTr("Exit fullscreen") : qsTr("Fullscreen")

                MouseArea {
                    id: fsMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: playerPage.toggleFullscreenRequested()
                }
            }

            Item {
                Layout.preferredWidth: 38
                visible: !playerPage.videoActive
            }
        }
    }

    // Sleek rounded floating Liquid Glass playback deck
    GlassSurface {
        id: playerBottomBar
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: playerPage.videoActive ? 22 : 0
        anchors.rightMargin: playerPage.videoActive ? 22 : 0
        anchors.bottomMargin: playerPage.videoActive ? 18 : 0
        height: bottomControlsCol.implicitHeight + 24
        radius: playerPage.videoActive ? 22 : 0
        glassEnabled: playerPage.glassEffects
        isLight: playerPage.videoActive ? false : playerPage.isLight
        surfaceColor: playerPage.hudSurface
        borderColor: playerPage.hudBorder
        highlightColor: playerPage.videoActive ? Qt.rgba(1, 1, 1, 0.26) : playerPage.highlightColor
        fillOpacity: playerPage.videoActive ? 0.68 : (playerPage.isLight ? 0.86 : 0.78)
        topRimOpacity: playerPage.videoActive ? 0.34 : (playerPage.isLight ? 0.85 : 0.28)
        elevated: playerPage.videoActive
        backdropItem: playerPage.videoActive ? null : playerPage.backdropItem
        z: 5
        opacity: playerPage.showChrome ? 1.0 : 0.0
        visible: opacity > 0.01

        transform: Translate {
            y: playerPage.showChrome ? 0 : 16
            Behavior on y { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        }

        Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        HoverHandler {
            onHoveredChanged: if (hovered) playerPage.revealControlsRequested()
        }

        ColumnLayout {
            id: bottomControlsCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            spacing: 10

            // Interactive capsule scrub bar
            Item {
                id: scrubber
                Layout.fillWidth: true
                Layout.preferredHeight: 20
                readonly property real dur: Math.max(0, backend.playerDurationMs)
                readonly property bool seekable: backend.playerPlaying && dur > 0
                property bool dragging: false
                property real dragRatio: 0
                readonly property real ratio: dragging
                    ? dragRatio
                    : (dur > 0 ? Math.max(0, Math.min(1, backend.playerPositionMs / dur)) : 0)
                readonly property bool active: scrubMouse.containsMouse || dragging
                readonly property real hoverRatio: width > 0 ? Math.max(0, Math.min(1, scrubMouse.mouseX / width)) : 0

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: scrubber.active ? 6 : 4
                    radius: height / 2
                    color: playerPage.videoActive
                        ? Qt.rgba(1, 1, 1, 0.22)
                        : Qt.rgba(playerPage.fgColor.r, playerPage.fgColor.g, playerPage.fgColor.b, 0.16)
                    Behavior on height { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

                    Rectangle {
                        visible: scrubber.seekable && scrubMouse.containsMouse && !scrubber.dragging
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: parent.width * scrubber.hoverRatio
                        radius: parent.radius
                        color: Qt.rgba(1, 1, 1, 0.24)
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: parent.width * scrubber.ratio
                        radius: parent.radius
                        color: playerPage.videoActive ? "#ffffff" : playerPage.accentColor
                    }
                }

                Rectangle {
                    visible: scrubber.seekable
                    anchors.verticalCenter: parent.verticalCenter
                    width: scrubber.active ? 14 : 0
                    height: width
                    radius: width / 2
                    x: Math.max(0, Math.min(parent.width - width, parent.width * scrubber.ratio - width / 2))
                    color: "#ffffff"
                    Behavior on width { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                }

                GlassSurface {
                    visible: scrubber.seekable && scrubber.active
                    y: -height - 14
                    x: Math.max(0, Math.min(parent.width - width,
                        parent.width * (scrubber.dragging ? scrubber.dragRatio : scrubber.hoverRatio) - width / 2))
                    width: hoverTimeLbl.implicitWidth + 16
                    height: 24
                    radius: 12
                    glassEnabled: playerPage.glassEffects
                    isLight: false
                    surfaceColor: "#161618"
                    borderColor: Qt.rgba(1, 1, 1, 0.20)
                    highlightColor: Qt.rgba(1, 1, 1, 0.28)
                    fillOpacity: 0.84

                    Label {
                        id: hoverTimeLbl
                        anchors.centerIn: parent
                        text: backend.formatDuration(scrubber.dur * (scrubber.dragging ? scrubber.dragRatio : scrubber.hoverRatio))
                        color: "#f5f5f7"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }

                MouseArea {
                    id: scrubMouse
                    anchors.fill: parent
                    enabled: scrubber.seekable
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onPressed: function(mouse) {
                        scrubber.dragging = true
                        scrubber.dragRatio = Math.max(0, Math.min(1, mouse.x / Math.max(1, width)))
                        playerPage.revealControlsRequested()
                    }
                    onPositionChanged: function(mouse) {
                        if (scrubber.dragging)
                            scrubber.dragRatio = Math.max(0, Math.min(1, mouse.x / Math.max(1, width)))
                        playerPage.revealControlsRequested()
                    }
                    onReleased: function(mouse) {
                        if (scrubber.dragging) {
                            const r = Math.max(0, Math.min(1, mouse.x / Math.max(1, width)))
                            scrubber.dragging = false
                            backend.seekPlayer(scrubber.dur * r)
                        }
                    }
                    onCanceled: scrubber.dragging = false
                }
            }

            // Transport + Volume + Time + Audio/Subtitles + Stop
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                spacing: 8

                Rectangle {
                    visible: backend.preparing
                    Layout.preferredWidth: cpLbl.implicitWidth + 26
                    Layout.preferredHeight: 32
                    radius: 16
                    color: cpMouse.containsMouse
                        ? Qt.rgba(playerPage.dangerColor.r, playerPage.dangerColor.g, playerPage.dangerColor.b, 0.18)
                        : Qt.rgba(playerPage.fgColor.r, playerPage.fgColor.g, playerPage.fgColor.b, 0.06)
                    border.color: Qt.rgba(playerPage.dangerColor.r, playerPage.dangerColor.g, playerPage.dangerColor.b, 0.45)
                    border.width: 1
                    scale: cpMouse.pressed ? 0.95 : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    Label {
                        id: cpLbl
                        anchors.centerIn: parent
                        text: qsTr("Cancel")
                        color: playerPage.semanticColor(playerPage.dangerColor)
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    MouseArea {
                        id: cpMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.cancelPreparing()
                    }
                }

                // Circular Play/Pause button
                Rectangle {
                    id: playPauseBtn
                    Layout.preferredWidth: 38
                    Layout.preferredHeight: 38
                    radius: 19
                    opacity: backend.playerPlaying ? 1.0 : 0.42
                    scale: playPauseMouse.pressed ? 0.91 : 1.0
                    transformOrigin: Item.Center
                    color: playerPage.videoActive
                        ? (playPauseMouse.containsMouse ? "#ffffff" : Qt.rgba(1, 1, 1, 0.92))
                        : (backend.playerPlaying ? playerPage.accentColor : Qt.rgba(playerPage.fgColor.r, playerPage.fgColor.g, playerPage.fgColor.b, 0.14))
                    Behavior on scale { NumberAnimation { duration: 80; easing.type: Easing.OutCubic } }

                    AppIcon {
                        anchors.centerIn: parent
                        anchors.horizontalCenterOffset: (backend.playerPlaying && !backend.playerPaused) ? 0 : 1
                        name: backend.playerPlaying && !backend.playerPaused ? "pause" : "play"
                        filled: true
                        width: 15
                        height: 15
                        color: playerPage.videoActive
                            ? "#0a0a0c"
                            : (backend.playerPlaying ? playerPage.accentFgColor : playerPage.hudSubtle)
                    }

                    MouseArea {
                        id: playPauseMouse
                        anchors.fill: parent
                        enabled: backend.playerPlaying
                        hoverEnabled: true
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: {
                            if (backend.playerPaused)
                                backend.resumePlayer()
                            else
                                backend.pausePlayer()
                            playerPage.revealControlsRequested()
                        }
                    }
                }

                Rectangle {
                    visible: backend.playerPlaying
                    Layout.preferredWidth: seekBackLbl.implicitWidth + 16
                    Layout.preferredHeight: 32
                    radius: 16
                    color: seekBackMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.14) : "transparent"
                    scale: seekBackMouse.pressed ? 0.92 : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    Label {
                        id: seekBackLbl
                        anchors.centerIn: parent
                        text: qsTr("-10s")
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: playerPage.hudFg
                    }

                    MouseArea {
                        id: seekBackMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { backend.seekPlayerRelative(-10000); playerPage.revealControlsRequested() }
                    }
                }

                Rectangle {
                    visible: backend.playerPlaying
                    Layout.preferredWidth: seekFwdLbl.implicitWidth + 16
                    Layout.preferredHeight: 32
                    radius: 16
                    color: seekFwdMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.14) : "transparent"
                    scale: seekFwdMouse.pressed ? 0.92 : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    Label {
                        id: seekFwdLbl
                        anchors.centerIn: parent
                        text: qsTr("+10s")
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: playerPage.hudFg
                    }

                    MouseArea {
                        id: seekFwdMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { backend.seekPlayerRelative(10000); playerPage.revealControlsRequested() }
                    }
                }

                // Clean volume capsule
                Rectangle {
                    visible: backend.playerPlaying
                    Layout.preferredWidth: volCapsuleRow.implicitWidth + 14
                    Layout.preferredHeight: 32
                    radius: 16
                    color: Qt.rgba(1, 1, 1, 0.08)

                    RowLayout {
                        id: volCapsuleRow
                        anchors.centerIn: parent
                        spacing: 6

                        Rectangle {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            radius: 13
                            color: muteMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.14) : "transparent"

                            AppIcon {
                                anchors.centerIn: parent
                                name: (backend.playerMuted || backend.playerVolume <= 0) ? "volumeMute" : "volume"
                                width: 15
                                height: 15
                                color: backend.playerMuted ? playerPage.hudSubtle : playerPage.hudFg
                            }

                            ToolTip.visible: playerPage.showChrome && muteMouse.containsMouse
                            ToolTip.delay: 450
                            ToolTip.text: backend.playerMuted ? qsTr("Unmute") : qsTr("Mute")

                            MouseArea {
                                id: muteMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: { backend.setPlayerMuted(!backend.playerMuted); playerPage.revealControlsRequested() }
                            }
                        }

                        Item {
                            id: volBar
                            Layout.preferredWidth: 70
                            Layout.preferredHeight: 22
                            visible: playerPage.width >= 720
                            readonly property real volRatio: backend.playerMuted ? 0 : Math.max(0, Math.min(1, backend.playerVolume / 100.0))

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                anchors.right: parent.right
                                height: 3.5
                                radius: 2
                                color: Qt.rgba(1, 1, 1, 0.24)

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: parent.width * volBar.volRatio
                                    radius: 2
                                    color: "#f5f5f7"
                                }
                            }

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: volMouse.containsMouse || volMouse.pressed ? 11 : 9
                                height: width
                                radius: width / 2
                                x: Math.max(0, Math.min(parent.width - width, parent.width * volBar.volRatio - width / 2))
                                color: "#ffffff"
                                Behavior on width { NumberAnimation { duration: 100 } }
                            }

                            MouseArea {
                                id: volMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                preventStealing: true
                                cursorShape: Qt.PointingHandCursor
                                function updateVol(mx) {
                                    const r = Math.max(0, Math.min(1, mx / Math.max(1, width)))
                                    const v = Math.round(r * 100)
                                    if (backend.playerMuted && v > 0)
                                        backend.setPlayerMuted(false)
                                    backend.setPlayerVolume(v)
                                    playerPage.revealControlsRequested()
                                }
                                onPressed: function(mouse) { updateVol(mouse.x) }
                                onPositionChanged: function(mouse) { if (pressed) updateVol(mouse.x) }
                            }
                        }
                    }
                }

                // Quiet tabular timecode
                RowLayout {
                    spacing: 4
                    Layout.leftMargin: 6
                    visible: backend.playerPlaying || backend.playerDurationMs > 0

                    Label {
                        text: backend.formatDuration(scrubber.dragging ? scrubber.dur * scrubber.dragRatio : backend.playerPositionMs)
                        color: playerPage.hudFg
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                    Label {
                        text: "/"
                        color: playerPage.hudSubtle
                        font.pixelSize: 12
                    }
                    Label {
                        text: backend.formatDuration(backend.playerDurationMs)
                        color: playerPage.hudSubtle
                        font.pixelSize: 12
                    }
                }

                Item { Layout.fillWidth: true }

                TrackMenuPill {
                    id: audioBtn
                    iconName: "waveform"
                    text: qsTr("Audio")
                    tracks: backend.playerAudioTracks
                    onTrackSelected: function(id) { backend.setPlayerAudioTrack(id) }
                }

                TrackMenuPill {
                    id: subTrackBtn
                    iconName: "captions"
                    text: qsTr("Subtitles")
                    tracks: backend.playerSubtitleTracks
                    onTrackSelected: function(id) { backend.setPlayerSubtitleTrack(id) }
                }

                // Clean Stop button
                Rectangle {
                    visible: backend.playerPlaying
                    Layout.preferredWidth: playerPage.width >= 760 ? stopRow.implicitWidth + 22 : 32
                    Layout.preferredHeight: 32
                    radius: 16
                    color: stopMouse.containsMouse
                        ? Qt.rgba(playerPage.dangerColor.r, playerPage.dangerColor.g, playerPage.dangerColor.b, 0.22)
                        : Qt.rgba(1, 1, 1, 0.08)
                    border.color: Qt.rgba(1, 1, 1, 0.12)
                    border.width: 1
                    scale: stopMouse.pressed ? 0.92 : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    RowLayout {
                        id: stopRow
                        anchors.centerIn: parent
                        spacing: 6

                        AppIcon {
                            name: "stop"
                            filled: true
                            Layout.preferredWidth: 10
                            Layout.preferredHeight: 10
                            color: stopMouse.containsMouse ? playerPage.dangerColor : "#f5f5f7"
                        }
                        Label {
                            visible: playerPage.width >= 760
                            text: qsTr("Stop")
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: stopMouse.containsMouse ? playerPage.dangerColor : "#f5f5f7"
                        }
                    }

                    MouseArea {
                        id: stopMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.stopPlayer()
                    }
                }
            }
        }
    }
}
