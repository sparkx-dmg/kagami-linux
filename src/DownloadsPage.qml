import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    property int activeDownloadsCount: 0
    property int topInset: 0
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

    readonly property int pad: width >= 760 ? 32 : 16
    readonly property color hairlineColor: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.08 : 0.09)
    readonly property color controlFill: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.05 : 0.07)
    readonly property color controlHover: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.09 : 0.12)

    function semanticColor(c) {
        return page.isLight ? Qt.darker(c, 1.18) : c
    }

    function formatEta(bytesDone, bytesTotal, downloadRate) {
        if (!bytesTotal || bytesTotal <= bytesDone || !downloadRate || downloadRate <= 0)
            return ""
        const secs = Math.min(86400 * 7, Math.ceil((bytesTotal - bytesDone) / downloadRate))
        return backend.formatDuration(secs * 1000)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: page.pad
        anchors.rightMargin: page.pad
        anchors.bottomMargin: page.pad
        anchors.topMargin: page.topInset > 0 ? (page.topInset + 16) : page.pad
        spacing: 18

        // Clean Apple header
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                text: qsTr("Downloads")
                font.pixelSize: 28
                font.weight: Font.DemiBold
                font.letterSpacing: -0.6
                color: page.fgColor
                horizontalAlignment: Text.AlignLeft
            }

            Label {
                visible: backend.downloads.length > 0
                text: qsTr("%1 active · %2 total").arg(page.activeDownloadsCount).arg(backend.downloads.length)
                font.pixelSize: 13
                color: page.subtleColor
                horizontalAlignment: Text.AlignLeft
            }
        }

        // Metered connection notice (calm neutral glass, zero alarmist neon)
        GlassSurface {
            Layout.fillWidth: true
            visible: backend.meteredBlocked
            glassEnabled: page.glassEffects
            isLight: page.isLight
            surfaceColor: page.surfaceColor
            borderColor: page.borderColor
            highlightColor: page.highlightColor
            backdropItem: page.backdropItem
            fillOpacity: page.backdropItem ? (page.isLight ? 0.68 : 0.56) : (page.isLight ? 0.78 : 0.62)
            radius: 14
            implicitHeight: meteredRow.implicitHeight + 20

            RowLayout {
                id: meteredRow
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 14
                anchors.topMargin: 10
                anchors.bottomMargin: 10
                spacing: 12

                AppIcon {
                    name: "info"
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                    color: page.subtleColor
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Downloads are paused on a metered connection (Wi-Fi only is enabled).")
                    font.pixelSize: 13
                    color: page.fgColor
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignLeft
                }

                Rectangle {
                    Layout.preferredWidth: allowLbl.implicitWidth + 24
                    Layout.preferredHeight: 30
                    radius: 15
                    color: allowMouse.containsMouse ? Qt.lighter(page.accentColor, 1.08) : page.accentColor
                    scale: allowMouse.pressed ? 0.96 : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    Label {
                        id: allowLbl
                        anchors.centerIn: parent
                        text: qsTr("Allow once")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: page.accentFgColor
                    }

                    MouseArea {
                        id: allowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.allowMeteredOnce()
                    }
                }
            }
        }

        GlassSurface {
            Layout.fillWidth: true
            visible: !backend.torrentAvailable
            glassEnabled: page.glassEffects
            isLight: page.isLight
            surfaceColor: page.surfaceColor
            borderColor: page.borderColor
            highlightColor: page.highlightColor
            fillOpacity: page.isLight ? 0.78 : 0.62
            radius: 14
            implicitHeight: torrentNote.implicitHeight + 24

            Label {
                id: torrentNote
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.topMargin: 12
                anchors.bottomMargin: 12
                text: backend.torrentUnavailableReason
                color: page.subtleColor
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                horizontalAlignment: Text.AlignLeft
            }
        }

        // Grouped inset glass queue card
        GlassSurface {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: backend.downloads.length > 0
            radius: 16
            glassEnabled: page.glassEffects
            isLight: page.isLight
            surfaceColor: page.surfaceColor
            borderColor: page.borderColor
            highlightColor: page.highlightColor
            backdropItem: page.backdropItem
            fillOpacity: page.backdropItem ? (page.isLight ? 0.68 : 0.56) : (page.isLight ? 0.78 : 0.60)

            ListView {
                id: dlList
                anchors.fill: parent
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                clip: true
                model: backend.downloads
                spacing: 0
                cacheBuffer: 240
                ScrollBar.vertical: ScrollBar {}

                delegate: Item {
                    id: dlRow
                    required property int index
                    required property var modelData
                    readonly property string st: modelData.state || "queued"
                    readonly property color stateColor: st === "completed"
                        ? page.successColor
                        : (st === "failed" || st === "stalled"
                            ? page.dangerColor
                            : (st === "paused" || st === "queued" ? page.subtleColor : page.accentColor))
                    readonly property real progressVal: Math.max(0, Math.min(1, modelData.progress || 0))
                    width: ListView.view.width
                    implicitHeight: dlInner.implicitHeight + 24

                    RowLayout {
                        id: dlInner
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        anchors.topMargin: 12
                        anchors.bottomMargin: 12
                        spacing: 14

                        // Rounded artwork thumbnail with anti-aliased MultiEffect mask + crisp inner hairline
                        Item {
                            Layout.preferredWidth: 46
                            Layout.preferredHeight: 66
                            Layout.alignment: Qt.AlignVCenter

                            RoundedImage {
                                id: dlCover
                                anchors.fill: parent
                                source: dlRow.modelData.localCoverUrl || ""
                                radius: 9
                                sourceWidth: 88
                                sourceHeight: 124
                                placeholderColor: Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.06)
                                rimWidth: 0.5
                                rimColor: Qt.rgba(1, 1, 1, page.isLight ? 0.25 : 0.14)
                            }

                            AppIcon {
                                anchors.centerIn: parent
                                name: "film"
                                width: 17
                                height: 17
                                color: page.subtleColor
                                visible: dlCover.status !== Image.Ready
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Label {
                                    Layout.fillWidth: true
                                    text: dlRow.modelData.displayName
                                        ? dlRow.modelData.displayName
                                        : ((dlRow.modelData.animeTitle && dlRow.modelData.episodeNumber > 0)
                                            ? qsTr("%1 — Episode %2").arg(dlRow.modelData.animeTitle).arg(dlRow.modelData.episodeNumber)
                                            : (dlRow.modelData.name || dlRow.modelData.animeTitle || dlRow.modelData.infoHash))
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    color: page.fgColor
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // Understated status dot + text (no loud pill soup)
                                RowLayout {
                                    spacing: 5

                                    Rectangle {
                                        Layout.preferredWidth: 6
                                        Layout.preferredHeight: 6
                                        radius: 3
                                        color: dlRow.stateColor
                                    }

                                    Label {
                                        text: {
                                            if (dlRow.st === "fetching_metadata") return qsTr("Fetching metadata")
                                            if (dlRow.st === "downloading") return qsTr("Downloading")
                                            if (dlRow.st === "paused") return qsTr("Paused")
                                            if (dlRow.st === "completed") return qsTr("Completed")
                                            if (dlRow.st === "stalled") return qsTr("Stalled")
                                            if (dlRow.st === "failed") return qsTr("Failed")
                                            return qsTr("Queued")
                                        }
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                        color: dlRow.st === "completed" || dlRow.st === "failed" || dlRow.st === "stalled"
                                            ? page.semanticColor(dlRow.stateColor)
                                            : page.subtleColor
                                    }
                                }

                                Label {
                                    Layout.minimumWidth: 34
                                    horizontalAlignment: Text.AlignRight
                                    text: qsTr("%1%").arg((dlRow.progressVal * 100).toLocaleString(Qt.locale(), 'f', 0))
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    color: page.fgColor
                                }
                            }

                            // Thin sleek capsule progress bar
                            Rectangle {
                                id: progTrack
                                Layout.fillWidth: true
                                Layout.preferredHeight: 4
                                radius: 2
                                color: Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.12)
                                clip: true

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: progTrack.width * dlRow.progressVal
                                    radius: 2
                                    color: dlRow.stateColor

                                    Behavior on width {
                                        enabled: page.visible && dlRow.st === "downloading"
                                        NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: !!(dlRow.modelData.error)
                                text: dlRow.modelData.error || ""
                                font.pixelSize: 11
                                color: page.semanticColor(page.dangerColor)
                                wrapMode: Text.WordWrap
                                horizontalAlignment: Text.AlignLeft
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    Layout.fillWidth: true
                                    text: {
                                        let parts = []
                                        if (dlRow.modelData.bytesTotal > 0)
                                            parts.push(qsTr("%1 / %2")
                                                .arg(backend.formatBytes(dlRow.modelData.bytesDone || 0))
                                                .arg(backend.formatBytes(dlRow.modelData.bytesTotal)))
                                        if (dlRow.st === "downloading") {
                                            parts.push("↓ " + backend.formatSpeed(dlRow.modelData.downloadRate || 0))
                                            const eta = page.formatEta(
                                                dlRow.modelData.bytesDone || 0,
                                                dlRow.modelData.bytesTotal || 0,
                                                dlRow.modelData.downloadRate || 0)
                                            if (eta !== "")
                                                parts.push(qsTr("ETA %1").arg(eta))
                                        }
                                        if ((dlRow.modelData.uploadRate || 0) > 0)
                                            parts.push("↑ " + backend.formatSpeed(dlRow.modelData.uploadRate))
                                        parts.push(qsTr("%1 peers").arg(dlRow.modelData.peers || 0))
                                        return parts.join(" · ")
                                    }
                                    font.pixelSize: 12
                                    color: page.subtleColor
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // Primary capsule: Play / Stream
                                Rectangle {
                                    Layout.preferredWidth: stLbl.implicitWidth + 32
                                    Layout.preferredHeight: 30
                                    radius: 15
                                    color: stMouse.pressed
                                        ? Qt.darker(page.accentColor, 1.12)
                                        : (stMouse.containsMouse ? Qt.lighter(page.accentColor, 1.08) : page.accentColor)
                                    scale: stMouse.pressed ? 0.95 : 1.0
                                    Behavior on scale { NumberAnimation { duration: 80 } }

                                    RowLayout {
                                        anchors.centerIn: parent
                                        spacing: 5
                                        AppIcon {
                                            name: "play"
                                            filled: true
                                            Layout.preferredWidth: 9
                                            Layout.preferredHeight: 9
                                            color: page.accentFgColor
                                        }
                                        Label {
                                            id: stLbl
                                            text: dlRow.st === "completed" ? qsTr("Play") : qsTr("Stream")
                                            font.pixelSize: 12
                                            font.weight: Font.DemiBold
                                            color: page.accentFgColor
                                        }
                                    }

                                    MouseArea {
                                        id: stMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.streamDownload(dlRow.modelData.infoHash)
                                    }
                                }

                                // Secondary capsule: Pause / Resume
                                Rectangle {
                                    visible: dlRow.st !== "completed" && dlRow.st !== "failed"
                                    Layout.preferredWidth: pLbl.implicitWidth + 24
                                    Layout.preferredHeight: 30
                                    radius: 15
                                    color: pMouse.containsMouse ? page.controlHover : page.controlFill
                                    border.width: 1
                                    border.color: page.hairlineColor
                                    scale: pMouse.pressed ? 0.95 : 1.0
                                    Behavior on scale { NumberAnimation { duration: 80 } }

                                    Label {
                                        id: pLbl
                                        anchors.centerIn: parent
                                        text: dlRow.st === "paused" ? qsTr("Resume") : qsTr("Pause")
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                        color: page.fgColor
                                    }

                                    MouseArea {
                                        id: pMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (dlRow.st === "paused")
                                                backend.resumeDownload(dlRow.modelData.infoHash)
                                            else
                                                backend.pauseDownload(dlRow.modelData.infoHash)
                                        }
                                    }
                                }

                                // Subtle icon action: Remove
                                Rectangle {
                                    Layout.preferredWidth: 30
                                    Layout.preferredHeight: 30
                                    radius: 15
                                    color: rmMouse.containsMouse
                                        ? Qt.rgba(page.dangerColor.r, page.dangerColor.g, page.dangerColor.b, 0.14)
                                        : "transparent"
                                    scale: rmMouse.pressed ? 0.92 : 1.0
                                    Behavior on scale { NumberAnimation { duration: 80 } }

                                    AppIcon {
                                        anchors.centerIn: parent
                                        name: "trash"
                                        width: 14
                                        height: 14
                                        color: rmMouse.containsMouse ? page.semanticColor(page.dangerColor) : page.subtleColor
                                    }

                                    ToolTip.visible: rmMouse.containsMouse
                                    ToolTip.delay: 450
                                    ToolTip.text: qsTr("Remove")

                                    MouseArea {
                                        id: rmMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.cancelDownload(dlRow.modelData.infoHash)
                                    }
                                }
                            }
                        }
                    }

                    // Inset hairline divider between queue rows
                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 76
                        anchors.rightMargin: 18
                        height: 1
                        visible: dlRow.index < dlList.count - 1
                        color: page.hairlineColor
                    }
                }
            }
        }

        // Refined empty state (zero heavy boxes)
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: backend.downloads.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 10
                width: Math.min(parent.width - 40, 380)

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 54
                    Layout.preferredHeight: 54
                    radius: 27
                    color: Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.05)
                    border.width: 1
                    border.color: page.hairlineColor

                    AppIcon {
                        anchors.centerIn: parent
                        name: "downloads"
                        width: 22
                        height: 22
                        strokeWidth: 1.5
                        color: page.subtleColor
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("No downloads yet.")
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    color: page.fgColor
                    horizontalAlignment: Text.AlignHCenter
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Stream or download an episode from any anime page to track it here.")
                    font.pixelSize: 13
                    color: page.subtleColor
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
