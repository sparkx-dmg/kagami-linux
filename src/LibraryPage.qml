import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

Item {
    id: page
    property int libraryTab: 0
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

    signal openAnime(int anilistId)
    signal openAnimeFrom(int anilistId, Item sourceItem)
    signal tabChanged(int tab)

    readonly property int pad: width >= 760 ? 32 : 16
    readonly property bool useMultiEffect: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
    readonly property color hairlineColor: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.08 : 0.09)
    readonly property color segTrackColor: isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color segThumbColor: isLight ? "#ffffff" : Qt.rgba(1, 1, 1, 0.18)

    function semanticColor(c) {
        return page.isLight ? Qt.darker(c, 1.18) : c
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: page.pad
        anchors.rightMargin: page.pad
        anchors.bottomMargin: page.pad
        anchors.topMargin: page.topInset > 0 ? (page.topInset + 16) : page.pad
        spacing: 20

        // Header + authentic Apple segmented control
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: qsTr("Library")
                font.pixelSize: 28
                font.weight: Font.DemiBold
                font.letterSpacing: -0.6
                color: page.fgColor
                horizontalAlignment: Text.AlignLeft
            }

            Rectangle {
                Layout.preferredWidth: segRow.implicitWidth + 6
                Layout.preferredHeight: 34
                radius: 10
                color: page.segTrackColor
                border.width: 1
                border.color: page.hairlineColor

                Item {
                    anchors.fill: parent
                    anchors.margins: 3

                    // Subtle contact shadow beneath sliding segmented thumb
                    RectangularShadow {
                        x: tabThumb.x
                        y: tabThumb.y
                        width: tabThumb.width
                        height: tabThumb.height
                        radius: tabThumb.radius
                        offset: Qt.vector2d(0, 1)
                        blur: 5
                        spread: -1
                        color: Qt.rgba(0, 0, 0, page.isLight ? 0.07 : 0.16)
                        visible: page.useMultiEffect
                    }

                    // Sliding rounded glass thumb
                    Rectangle {
                        id: tabThumb
                        y: 0
                        height: parent.height
                        radius: 8
                        color: page.segThumbColor
                        border.width: 0.5
                        border.color: page.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.18)
                        x: page.libraryTab === 0 ? savedSegBtn.x : histSegBtn.x
                        width: page.libraryTab === 0 ? savedSegBtn.width : histSegBtn.width
                        z: 0
                        Behavior on x { SpringAnimation { spring: 4.0; damping: 0.34; mass: 0.72 } }
                        Behavior on width { SpringAnimation { spring: 4.2; damping: 0.38; mass: 0.72 } }
                    }

                    RowLayout {
                        id: segRow
                        anchors.fill: parent
                        spacing: 2
                        z: 1

                        Item {
                            id: savedSegBtn
                            Layout.preferredWidth: savedTabLbl.implicitWidth + 28
                            Layout.fillHeight: true

                            Label {
                                id: savedTabLbl
                                anchors.centerIn: parent
                                text: qsTr("Saved (%1)").arg(backend.library.length)
                                font.pixelSize: 12
                                font.weight: page.libraryTab === 0 ? Font.DemiBold : Font.Medium
                                color: page.libraryTab === 0 ? page.fgColor : page.subtleColor
                                Behavior on color { ColorAnimation { duration: 140 } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: page.tabChanged(0)
                            }
                        }

                        Item {
                            id: histSegBtn
                            Layout.preferredWidth: histTabLbl.implicitWidth + 28
                            Layout.fillHeight: true

                            Label {
                                id: histTabLbl
                                anchors.centerIn: parent
                                text: qsTr("History (%1)").arg(backend.watchHistory.length)
                                font.pixelSize: 12
                                font.weight: page.libraryTab === 1 ? Font.DemiBold : Font.Medium
                                color: page.libraryTab === 1 ? page.fgColor : page.subtleColor
                                Behavior on color { ColorAnimation { duration: 140 } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: page.tabChanged(1)
                            }
                        }
                    }
                }
            }
        }

        // Saved tab: optional Continue Watching strip + art-first poster grid
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.libraryTab === 0 && (backend.library.length > 0 || backend.continueWatching.length > 0)
            spacing: 20

            ColumnLayout {
                Layout.fillWidth: true
                visible: backend.continueWatching.length > 0
                spacing: 10

                Label {
                    text: qsTr("Continue watching")
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    color: page.fgColor
                    horizontalAlignment: Text.AlignLeft
                }

                ListView {
                    id: libContinueList
                    Layout.fillWidth: true
                    Layout.preferredHeight: 112
                    orientation: ListView.Horizontal
                    spacing: 14
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    cacheBuffer: 220
                    model: backend.continueWatching

                    delegate: GlassSurface {
                        id: libCwCard
                        required property var modelData
                        width: 280
                        height: 106
                        radius: 18
                        glassEnabled: page.glassEffects
                        isLight: page.isLight
                        backdropItem: page.backdropItem
                        surfaceColor: page.surfaceColor
                        borderColor: libCwMouse.containsMouse
                            ? Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.24)
                            : page.borderColor
                        highlightColor: page.highlightColor
                        fillOpacity: page.isLight ? 0.74 : 0.58

                        scale: libCwMouse.pressed ? 0.975 : (libCwMouse.containsMouse ? 1.014 : 1.0)
                        transformOrigin: Item.Center
                        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0] } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 12

                            // Concentric rounded artwork thumbnail (outer 18 - pad 8 = 10)
                            Item {
                                Layout.preferredWidth: 66
                                Layout.fillHeight: true

                                RoundedImage {
                                    id: libCwCover
                                    anchors.fill: parent
                                    source: libCwCard.modelData.localCoverUrl || ""
                                    radius: 10
                                    sourceWidth: 96
                                    sourceHeight: 136
                                    fadeIn: false
                                    placeholderColor: Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.06)
                                    rimWidth: 0.5
                                    rimColor: Qt.rgba(1, 1, 1, page.isLight ? 0.28 : 0.14)
                                }

                                AppIcon {
                                    anchors.centerIn: parent
                                    name: "film"
                                    width: 18
                                    height: 18
                                    color: page.subtleColor
                                    visible: libCwCover.status !== Image.Ready
                                }

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 28
                                    height: 28
                                    radius: 14
                                    color: Qt.rgba(0.06, 0.06, 0.08, 0.66)
                                    border.color: Qt.rgba(1, 1, 1, 0.36)
                                    border.width: 1
                                    opacity: libCwMouse.containsMouse ? 1.0 : 0.0
                                    scale: libCwMouse.containsMouse ? 1.0 : 0.86
                                    Behavior on opacity { NumberAnimation { duration: 140 } }
                                    Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutQuint } }

                                    AppIcon {
                                        anchors.centerIn: parent
                                        anchors.horizontalCenterOffset: 1
                                        name: "play"
                                        filled: true
                                        width: 10
                                        height: 10
                                        color: "#ffffff"
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.rightMargin: 6
                                Layout.topMargin: 6
                                Layout.bottomMargin: 6
                                spacing: 4

                                Label {
                                    Layout.fillWidth: true
                                    text: libCwCard.modelData.animeTitle || ""
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    color: page.fgColor
                                    maximumLineCount: 1
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignLeft
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Episode %1 · %2")
                                        .arg(libCwCard.modelData.episodeNumber)
                                        .arg(backend.formatDuration(libCwCard.modelData.positionMs || 0))
                                    font.pixelSize: 11
                                    color: page.subtleColor
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignLeft
                                }

                                Item { Layout.fillHeight: true }

                                // Compact capsule progress bar (clamped 0..1)
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 3.5
                                    radius: 2
                                    color: Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.14)

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        width: parent.width * Math.max(0, Math.min(1, libCwCard.modelData.progress || 0))
                                        radius: 2
                                        color: page.accentColor
                                    }
                                }
                            }
                        }

                        MouseArea {
                            id: libCwMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                page.openAnimeFrom(libCwCard.modelData.animeId, libCwCard)
                                page.openAnime(libCwCard.modelData.animeId)
                            }
                        }
                    }
                }
            }

            GridView {
                id: libraryGrid
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: backend.library.length > 0
                clip: true
                cellWidth: Math.max(168, width / Math.max(2, Math.floor(width / 184)))
                cellHeight: 306
                cacheBuffer: 240
                model: backend.library
                ScrollBar.vertical: ScrollBar {}

                delegate: Item {
                    required property var modelData
                    width: libraryGrid.cellWidth
                    height: libraryGrid.cellHeight

                    AnimePosterCard {
                        id: libPosterCard
                        anchors.fill: parent
                        anchors.margins: 8
                        animeData: modelData
                        glassEffects: page.glassEffects
                        isLight: page.isLight
                        surfaceColor: page.surfaceColor
                        hoverColor: page.hoverColor
                        accentColor: page.accentColor
                        accentFgColor: page.accentFgColor
                        fgColor: page.fgColor
                        borderColor: page.borderColor
                        subtleColor: page.subtleColor
                        highlightColor: page.highlightColor
                        cardRadius: 14
                        onClicked: {
                            page.openAnimeFrom(modelData.anilistId, libPosterCard.posterItem)
                            page.openAnime(modelData.anilistId)
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: backend.library.length === 0

                Label {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 40, 420)
                    text: qsTr("Your library is empty. Open an anime and click Add to library.")
                    font.pixelSize: 13
                    color: page.subtleColor
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Clean understated empty state for Saved tab
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.libraryTab === 0 && backend.library.length === 0 && backend.continueWatching.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 12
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
                        name: "library"
                        width: 22
                        height: 22
                        strokeWidth: 1.5
                        color: page.subtleColor
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Your library is empty. Open an anime and click Add to library.")
                    font.pixelSize: 14
                    color: page.subtleColor
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Watch history: clean macOS inset hairline list inside a single glass container
        GlassSurface {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.libraryTab === 1 && backend.watchHistory.length > 0
            radius: 16
            glassEnabled: page.glassEffects
            isLight: page.isLight
            surfaceColor: page.surfaceColor
            borderColor: page.borderColor
            highlightColor: page.highlightColor
            backdropItem: page.backdropItem
            fillOpacity: page.backdropItem ? (page.isLight ? 0.68 : 0.56) : (page.isLight ? 0.78 : 0.60)

            ListView {
                id: historyList
                anchors.fill: parent
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                clip: true
                model: backend.watchHistory
                spacing: 0
                cacheBuffer: 240
                ScrollBar.vertical: ScrollBar {}

                delegate: Item {
                    id: historyRow
                    required property int index
                    required property var modelData
                    readonly property real progressRatio: modelData.watched
                        ? 1.0
                        : (modelData.durationMs > 0
                            ? Math.max(0, Math.min(1, (modelData.positionMs || 0) / modelData.durationMs))
                            : 0)
                    width: ListView.view.width
                    height: 70

                    // Inset rounded hover wash
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        anchors.topMargin: 2
                        anchors.bottomMargin: 2
                        radius: 10
                        color: historyMouse.containsMouse
                            ? Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, page.isLight ? 0.045 : 0.06)
                            : "transparent"
                    }

                    MouseArea {
                        id: historyMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            page.openAnimeFrom(historyRow.modelData.animeId, historyRow)
                            page.openAnime(historyRow.modelData.animeId)
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        anchors.topMargin: 9
                        anchors.bottomMargin: 9
                        spacing: 13

                        Rectangle {
                            Layout.preferredWidth: 36
                            Layout.fillHeight: true
                            radius: 7
                            color: Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.06)
                            clip: true

                            AppIcon {
                                anchors.centerIn: parent
                                name: "film"
                                width: 14
                                height: 14
                                color: page.subtleColor
                                visible: histCover.status !== Image.Ready
                            }

                            Image {
                                id: histCover
                                anchors.fill: parent
                                source: historyRow.modelData.localCoverUrl || ""
                                sourceSize.width: 80
                                sourceSize.height: 112
                                asynchronous: true
                                cache: true
                                fillMode: Image.PreserveAspectCrop
                            }

                            Rectangle {
                                anchors.fill: parent
                                radius: 7
                                color: "transparent"
                                border.width: 0.5
                                border.color: Qt.rgba(1, 1, 1, page.isLight ? 0.25 : 0.14)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            Label {
                                Layout.fillWidth: true
                                text: historyRow.modelData.animeTitle || ""
                                color: page.fgColor
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignLeft
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                AppIcon {
                                    visible: !!historyRow.modelData.watched
                                    name: "check"
                                    Layout.preferredWidth: 12
                                    Layout.preferredHeight: 12
                                    strokeWidth: 2.0
                                    color: page.semanticColor(page.successColor)
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: historyRow.modelData.watched
                                        ? qsTr("Episode %1 · Watched").arg(historyRow.modelData.episodeNumber)
                                        : qsTr("Episode %1 · %2").arg(historyRow.modelData.episodeNumber).arg(backend.formatDuration(historyRow.modelData.positionMs || 0))
                                    color: historyRow.modelData.watched ? page.semanticColor(page.successColor) : page.subtleColor
                                    font.pixelSize: 12
                                    horizontalAlignment: Text.AlignLeft
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.maximumWidth: 260
                                Layout.preferredHeight: 3
                                radius: 1.5
                                visible: !historyRow.modelData.watched && historyRow.progressRatio > 0.001
                                color: Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.12)

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: parent.width * historyRow.progressRatio
                                    radius: 1.5
                                    color: page.accentColor
                                }
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: remLbl.implicitWidth + 22
                            Layout.preferredHeight: 28
                            radius: 14
                            color: remMouse.containsMouse
                                ? Qt.rgba(page.fgColor.r, page.fgColor.g, page.fgColor.b, 0.09)
                                : "transparent"
                            scale: remMouse.pressed ? 0.94 : 1.0
                            Behavior on scale { NumberAnimation { duration: 80 } }

                            Label {
                                id: remLbl
                                anchors.centerIn: parent
                                text: qsTr("Remove")
                                font.pixelSize: 12
                                color: remMouse.containsMouse ? page.fgColor : page.subtleColor
                            }

                            MouseArea {
                                id: remMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.removeHistoryItem(historyRow.modelData.episodeId)
                            }
                        }
                    }

                    // Inset hairline divider between rows
                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 65
                        anchors.rightMargin: 18
                        height: 1
                        visible: historyRow.index < historyList.count - 1
                        color: page.hairlineColor
                    }
                }
            }
        }

        // Clean understated empty state for History tab
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.libraryTab === 1 && backend.watchHistory.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 12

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
                        name: "clock"
                        width: 22
                        height: 22
                        strokeWidth: 1.5
                        color: page.subtleColor
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("No watch history yet.")
                    font.pixelSize: 14
                    color: page.subtleColor
                }
            }
        }
    }
}
