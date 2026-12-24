import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Dynamic-Island / Apple Music floating Liquid Glass playback capsule.
// Concentric corner geometry: outer radius 20, inner padding 10 -> artwork radius 10.
Item {
    id: bar
    property bool preparing: false
    property string preparingTitle: ""
    property string preparingText: ""
    property real preparingProgress: 0

    property bool playing: false
    property bool paused: false
    property bool buffering: false
    property string playerTitle: ""
    property string playerSubtitle: ""
    property string playerCoverUrl: ""
    property real positionMs: 0
    property real durationMs: 0

    property bool glassEffects: true
    property bool isLight: theme.light
    property color chromeColor: theme.background
    property color hoverColor: theme.colors.selection
    property color accentColor: theme.accent
    property color accentFgColor: theme.accentForeground
    property color fgColor: theme.foreground
    property color borderColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.60)
    property color highlightColor: "#ffffff"
    property color dangerColor: theme.colors.red !== undefined ? theme.colors.red : "#ff453a"
    property int effRadius: 12
    property Item backdropItem: null

    signal cancelPreparing()
    signal togglePlayPause()
    signal stopPlayback()
    signal seekTo(real ms)
    signal expand()

    readonly property bool showBar: preparing || playing
    implicitHeight: showBar ? 82 : 0
    opacity: showBar ? 1.0 : 0.0
    visible: implicitHeight > 0.5 || opacity > 0.01
    clip: false

    transform: Translate {
        y: bar.showBar ? 0 : 16
        Behavior on y { NumberAnimation { duration: 300; easing.type: Easing.OutQuint } }
    }

    Behavior on implicitHeight { NumberAnimation { duration: 280; easing.type: Easing.OutQuint } }
    Behavior on opacity { NumberAnimation { duration: 210; easing.type: Easing.OutCubic } }

    // Floating Apple Liquid Glass capsule (blurs actual scrolling page content beneath it)
    GlassSurface {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 12
        anchors.topMargin: 4
        radius: 22
        glassEnabled: bar.glassEffects
        isLight: bar.isLight
        surfaceColor: bar.chromeColor
        borderColor: bar.borderColor
        highlightColor: bar.highlightColor
        backdropItem: bar.backdropItem
        elevated: true
        fillOpacity: bar.glassEffects
            ? (bar.isLight ? 0.68 : 0.58)
            : 1.0
        sheenStrength: 1.05

        // Thin hairline progress track flush along the top inner lip
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.leftMargin: 18
            height: 2
            radius: 1
            visible: bar.showBar
            width: {
                const maxW = Math.max(0, parent.width - 36)
                if (bar.preparing)
                    return maxW * Math.max(0.04, Math.min(1.0, bar.preparingProgress))
                if (bar.playing && bar.durationMs > 0)
                    return maxW * Math.max(0.0, Math.min(1.0, bar.positionMs / bar.durationMs))
                return 0
            }
            color: bar.fgColor
            opacity: 0.55
            Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        }

        // ---- Mode A: Preparing stream ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12
            visible: bar.preparing

            Rectangle {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 38
                radius: 10
                color: bar.isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.08)
                border.color: bar.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.10)
                border.width: 1

                BusyIndicator {
                    anchors.centerIn: parent
                    width: 28
                    height: 28
                    padding: 0
                    scale: 0.72
                    running: bar.preparing && bar.visible
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        text: bar.preparingTitle !== "" ? bar.preparingTitle : qsTr("Preparing stream…")
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: bar.fgColor
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                    }

                    Label {
                        text: bar.preparingProgress > 0
                            ? qsTr("%1%").arg((bar.preparingProgress * 100).toLocaleString(Qt.locale(), 'f', 0))
                            : ""
                        visible: text.length > 0
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: bar.fgColor
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    // Clean Apple capsule progress bar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 300
                        Layout.preferredHeight: 4
                        radius: 2
                        color: bar.isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.14)
                        clip: true

                        Rectangle {
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            radius: 2
                            width: bar.preparingProgress > 0.001
                                ? parent.width * Math.max(0, Math.min(1, bar.preparingProgress))
                                : parent.width * 0.25
                            color: bar.accentColor
                            Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: bar.preparingText !== "" ? bar.preparingText : qsTr("Buffering initial video data…")
                        font.pixelSize: 11
                        color: bar.subtleColor
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                    }
                }
            }

            Button {
                id: cancelBtn
                text: qsTr("Cancel")
                focusPolicy: Qt.NoFocus
                leftPadding: 14
                rightPadding: 14
                topPadding: 6
                bottomPadding: 6
                scale: cancelBtn.pressed ? 0.96 : 1.0
                transformOrigin: Item.Center
                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                onClicked: bar.cancelPreparing()
                background: Rectangle {
                    z: 0
                    implicitWidth: 70
                    implicitHeight: 30
                    radius: 15
                    color: cancelBtn.hovered
                        ? Qt.rgba(bar.dangerColor.r, bar.dangerColor.g, bar.dangerColor.b, 0.16)
                        : (bar.isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.08))
                    border.color: cancelBtn.hovered
                        ? Qt.rgba(bar.dangerColor.r, bar.dangerColor.g, bar.dangerColor.b, 0.35)
                        : bar.borderColor
                    border.width: 1
                    Behavior on color { ColorAnimation { duration: 120 } }
                }
                contentItem: Label {
                    z: 1
                    text: cancelBtn.text
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    color: cancelBtn.hovered ? bar.dangerColor : bar.fgColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }

        // ---- Mode B: Live playback ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 12
            spacing: 12
            visible: !bar.preparing && bar.playing

            Item {
                Layout.preferredWidth: Math.min(280, Math.max(180, bar.width * 0.28))
                Layout.fillHeight: true

                RowLayout {
                    anchors.fill: parent
                    spacing: 11

                    // Concentric 12px rounded artwork thumbnail (outer 22 - padding 10 = 12)
                    Rectangle {
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 46
                        radius: 12
                        color: bar.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.08)
                        border.color: bar.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.14)
                        border.width: 1
                        clip: true
                        scale: infoMouse.containsMouse ? 1.04 : 1.0
                        transformOrigin: Item.Center
                        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutQuint } }

                        AppIcon {
                            anchors.centerIn: parent
                            name: "film"
                            width: 15
                            height: 15
                            color: bar.subtleColor
                            visible: miniCover.status !== Image.Ready
                        }

                        Image {
                            id: miniCover
                            anchors.fill: parent
                            source: bar.showBar ? bar.playerCoverUrl : ""
                            sourceSize.width: 88
                            sourceSize.height: 124
                            asynchronous: true
                            cache: false
                            fillMode: Image.PreserveAspectCrop
                            opacity: status === Image.Ready ? 1.0 : 0.0
                            Behavior on opacity { NumberAnimation { duration: 160 } }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Label {
                            Layout.fillWidth: true
                            text: bar.playerTitle !== "" ? bar.playerTitle : qsTr("Playing")
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            font.letterSpacing: -0.1
                            color: bar.fgColor
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignLeft
                        }

                        Label {
                            Layout.fillWidth: true
                            text: bar.buffering
                                ? qsTr("Buffering…")
                                : (bar.playerSubtitle !== ""
                                    ? bar.playerSubtitle
                                    : (bar.paused ? qsTr("Paused") : qsTr("Playing")))
                            font.pixelSize: 11
                            color: bar.subtleColor
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignLeft
                        }
                    }
                }

                MouseArea {
                    id: infoMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bar.expand()
                }
            }

            // Scrubber + tabular timestamps
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                visible: bar.width >= 600

                Label {
                    text: backend.formatDuration(bar.positionMs)
                    font.pixelSize: 11
                    color: bar.subtleColor
                    Layout.preferredWidth: 40
                    horizontalAlignment: Text.AlignRight
                }

                // Custom Apple capsule scrubber (zero clunky Material ball handle)
                Item {
                    id: miniScrub
                    Layout.fillWidth: true
                    Layout.preferredHeight: 22
                    readonly property real ratio: bar.durationMs > 0
                        ? Math.max(0.0, Math.min(1.0, bar.positionMs / bar.durationMs))
                        : 0.0
                    readonly property bool active: miniScrubMouse.containsMouse || miniScrubMouse.pressed

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: miniScrub.active ? 6 : 4
                        radius: height * 0.5
                        color: bar.isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.16)
                        Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutQuint } }

                        Rectangle {
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            radius: parent.radius
                            width: Math.max(0, parent.width * miniScrub.ratio)
                            color: bar.fgColor
                            opacity: miniScrub.active ? 0.95 : 0.78
                            Behavior on opacity { NumberAnimation { duration: 120 } }
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 12
                        height: 12
                        radius: 6
                        x: Math.max(0, Math.min(parent.width - width, parent.width * miniScrub.ratio - width * 0.5))
                        color: "#ffffff"
                        border.width: 0.5
                        border.color: Qt.rgba(0, 0, 0, 0.18)
                        opacity: (miniScrub.active && bar.durationMs > 0) ? 1.0 : 0.0
                        scale: miniScrubMouse.pressed ? 1.18 : 1.0
                        Behavior on opacity { NumberAnimation { duration: 140 } }
                        Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutQuint } }
                    }

                    MouseArea {
                        id: miniScrubMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: bar.durationMs > 0
                        cursorShape: Qt.PointingHandCursor
                        function seekAt(mx) {
                            const frac = Math.max(0, Math.min(1, mx / Math.max(1, width)))
                            bar.seekTo(frac * bar.durationMs)
                        }
                        onClicked: function(mouse) { seekAt(mouse.x) }
                        onPositionChanged: function(mouse) { if (pressed) seekAt(mouse.x) }
                    }
                }

                Label {
                    text: backend.formatDuration(bar.durationMs)
                    font.pixelSize: 11
                    color: bar.subtleColor
                    Layout.preferredWidth: 40
                    horizontalAlignment: Text.AlignLeft
                }
            }

            // Minimal circular Apple transport controls
            RowLayout {
                spacing: 4

                Rectangle {
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    radius: 17
                    color: ppMouse.pressed
                        ? Qt.darker(bar.fgColor, 1.14)
                        : (ppMouse.containsMouse ? Qt.rgba(bar.fgColor.r, bar.fgColor.g, bar.fgColor.b, 0.90) : bar.fgColor)
                    scale: ppMouse.pressed ? 0.92 : (ppMouse.containsMouse ? 1.04 : 1.0)
                    transformOrigin: Item.Center
                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }

                    AppIcon {
                        anchors.centerIn: parent
                        anchors.horizontalCenterOffset: bar.paused ? 1 : 0
                        name: bar.paused ? "play" : "pause"
                        filled: true
                        width: 14
                        height: 14
                        color: bar.isLight ? "#ffffff" : "#0a0a0c"
                    }

                    MouseArea {
                        id: ppMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: bar.togglePlayPause()
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    radius: 15
                    color: expMouse.containsMouse
                        ? (bar.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.10))
                        : "transparent"
                    scale: expMouse.pressed ? 0.92 : 1.0
                    transformOrigin: Item.Center
                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                    AppIcon {
                        anchors.centerIn: parent
                        name: "expand"
                        width: 13
                        height: 13
                        strokeWidth: 1.75
                        color: expMouse.containsMouse ? bar.fgColor : bar.subtleColor
                    }

                    MouseArea {
                        id: expMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: bar.expand()
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    radius: 15
                    color: stopMouse.containsMouse
                        ? Qt.rgba(bar.dangerColor.r, bar.dangerColor.g, bar.dangerColor.b, 0.15)
                        : "transparent"
                    scale: stopMouse.pressed ? 0.92 : 1.0
                    transformOrigin: Item.Center
                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                    AppIcon {
                        anchors.centerIn: parent
                        name: "close"
                        width: 13
                        height: 13
                        strokeWidth: 1.9
                        color: stopMouse.containsMouse ? bar.dangerColor : bar.subtleColor
                    }

                    MouseArea {
                        id: stopMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: bar.stopPlayback()
                    }
                }
            }
        }
    }
}
