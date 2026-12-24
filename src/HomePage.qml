import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: homeScroll
    property bool activePage: true
    property int topInset: 0
    property int activeDownloadsCount: 0
    property var heroItems: []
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
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.72)
    property color highlightColor: Qt.rgba(1, 1, 1, 0.24)
    property color dangerColor: theme.colors.red !== undefined ? theme.colors.red : "#d35f5f"
    property color successColor: theme.colors.green !== undefined ? theme.colors.green : "#4ea854"
    property int effRadius: theme.radius
    property Item backdropItem: null
    property bool hideSearchTriggerDuringMorph: false
    readonly property alias searchTriggerItem: homeSearchBtn

    signal openAnime(int anilistId)
    signal openAnimeFrom(int anilistId, Item sourceItem)
    signal openSearch()
    signal openSearchFrom(Item sourceItem)
    signal openHistory()
    signal openHistoryFrom(Item sourceItem)
    signal openLibrary()
    signal openLibraryFrom(Item sourceItem)
    signal openDownloads()
    signal openDownloadsFrom(Item sourceItem)
    signal openGenre(string genre)
    signal openGenreFrom(string genre, Item sourceItem)
    signal heroArtworkChanged(string url)

    function semanticColor(c) {
        return homeScroll.isLight ? Qt.darker(c, 1.30) : c
    }

    function scrollHorizontal(view, anim, delta) {
        const maxX = Math.max(0, view.contentWidth - view.width)
        const base = anim.running ? anim.to : view.contentX
        const target = Math.max(0, Math.min(maxX, base + delta))
        if (Math.abs(target - view.contentX) < 0.5)
            return
        anim.stop()
        anim.from = view.contentX
        anim.to = target
        anim.start()
    }

    readonly property int pad: width >= 760 ? 32 : 18

    component CarouselArrowButton: GlassSurface {
        id: cArrow
        property bool canScroll: false
        property string iconName: "chevronLeft"
        signal triggered()

        Layout.preferredWidth: 30
        Layout.preferredHeight: 30
        radius: 15
        glassEnabled: homeScroll.glassEffects
        isLight: homeScroll.isLight
        backdropItem: homeScroll.backdropItem
        surfaceColor: cArrowMouse.containsMouse && cArrow.canScroll ? homeScroll.hoverColor : homeScroll.surfaceColor
        borderColor: homeScroll.borderColor
        highlightColor: homeScroll.highlightColor
        fillOpacity: homeScroll.isLight ? 0.72 : 0.56
        opacity: cArrow.canScroll ? 1.0 : 0.36
        scale: cArrowMouse.pressed && cArrow.canScroll ? 0.90 : 1.0
        Behavior on opacity { NumberAnimation { duration: 140 } }
        Behavior on scale { NumberAnimation { duration: 90 } }

        AppIcon {
            anchors.centerIn: parent
            name: cArrow.iconName
            width: 13
            height: 13
            color: homeScroll.fgColor
        }

        MouseArea {
            id: cArrowMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: cArrow.canScroll
            cursorShape: cArrow.canScroll ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: cArrow.triggered()
        }
    }

    function openItemFromTopWidget(item, sourceItem) {
        if (!item)
            return
        const id = Number(item.anilistId || item.animeId || 0)
        if (id > 0) {
            homeScroll.openAnimeFrom(id, sourceItem)
            homeScroll.openAnime(id)
        }
    }

    clip: true
    contentWidth: width
    contentHeight: homeColumn.implicitHeight + pad * 2 + 56
    boundsBehavior: Flickable.DragAndOvershootBounds
    ScrollBar.vertical: ScrollBar {}

    ColumnLayout {
        id: homeColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: homeScroll.pad
        anchors.rightMargin: homeScroll.pad
        anchors.topMargin: homeScroll.topInset > 0 ? (homeScroll.topInset + 10) : 22
        spacing: 28

        // Compact mobile-only header (desktop uses the top Bento command bar)
        RowLayout {
            Layout.fillWidth: true
            visible: homeScroll.topInset === 0
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: qsTr("Discover")
                font.pixelSize: 30
                font.weight: Font.DemiBold
                font.letterSpacing: -0.6
                color: homeScroll.fgColor
                horizontalAlignment: Text.AlignLeft
            }

            Button {
                id: homeRefreshBtn
                text: backend.homeLoading ? qsTr("Refreshing…") : qsTr("Refresh")
                enabled: !backend.homeLoading
                focusPolicy: Qt.NoFocus
                leftPadding: 14
                rightPadding: 14
                topPadding: 7
                bottomPadding: 7
                scale: homeRefreshBtn.pressed ? 0.96 : 1.0
                Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
                onClicked: backend.refreshHome()
                background: GlassSurface {
                    z: 0
                    implicitWidth: 88
                    implicitHeight: 34
                    radius: 17
                    glassEnabled: homeScroll.glassEffects
                    isLight: homeScroll.isLight
                    backdropItem: homeScroll.backdropItem
                    surfaceColor: homeRefreshBtn.hovered ? homeScroll.hoverColor : homeScroll.surfaceColor
                    borderColor: homeScroll.borderColor
                    highlightColor: homeScroll.highlightColor
                    fillOpacity: homeScroll.isLight ? 0.72 : 0.56
                }
                contentItem: RowLayout {
                    z: 1
                    spacing: 6
                    Item { Layout.fillWidth: true }
                    AppIcon {
                        id: homeRefreshIcon
                        name: "refresh"
                        Layout.preferredWidth: 13
                        Layout.preferredHeight: 13
                        color: homeRefreshBtn.enabled ? homeScroll.fgColor : homeScroll.subtleColor
                        RotationAnimation on rotation {
                            from: 0
                            to: 360
                            duration: 820
                            loops: Animation.Infinite
                            running: homeScroll.activePage && backend.homeLoading && homeRefreshBtn.visible
                            onRunningChanged: {
                                if (!running)
                                    homeRefreshIcon.rotation = 0
                            }
                        }
                    }
                    Label {
                        text: homeRefreshBtn.text
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: homeRefreshBtn.enabled ? homeScroll.fgColor : homeScroll.subtleColor
                    }
                    Item { Layout.fillWidth: true }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }

            Button {
                id: homeSearchBtn
                text: qsTr("Search")
                focusPolicy: Qt.NoFocus
                padding: 0
                scale: homeSearchBtn.pressed ? 0.92 : 1.0
                opacity: homeScroll.hideSearchTriggerDuringMorph ? 0.0 : 1.0
                Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
                onClicked: {
                    homeScroll.openSearchFrom(homeSearchBtn)
                    homeScroll.openSearch()
                }
                ToolTip.visible: homeSearchBtn.hovered
                ToolTip.delay: 400
                ToolTip.text: homeSearchBtn.text
                background: GlassSurface {
                    z: 0
                    implicitWidth: 34
                    implicitHeight: 34
                    radius: 17
                    glassEnabled: homeScroll.glassEffects
                    isLight: homeScroll.isLight
                    backdropItem: homeScroll.backdropItem
                    surfaceColor: homeSearchBtn.hovered ? homeScroll.hoverColor : homeScroll.surfaceColor
                    borderColor: homeScroll.borderColor
                    highlightColor: homeScroll.highlightColor
                    fillOpacity: homeScroll.isLight ? 0.72 : 0.56
                }
                contentItem: Item {
                    z: 1
                    AppIcon {
                        anchors.centerIn: parent
                        name: "search"
                        width: 14
                        height: 14
                        color: homeScroll.fgColor
                    }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }

        // Subtle error glass bar
        GlassSurface {
            Layout.fillWidth: true
            visible: backend.homeError !== ""
            glassEnabled: homeScroll.glassEffects
            isLight: homeScroll.isLight
            backdropItem: homeScroll.backdropItem
            surfaceColor: homeScroll.surfaceColor
            tintColor: Qt.rgba(homeScroll.dangerColor.r, homeScroll.dangerColor.g, homeScroll.dangerColor.b, 0.10)
            borderColor: Qt.rgba(homeScroll.dangerColor.r, homeScroll.dangerColor.g, homeScroll.dangerColor.b, 0.35)
            highlightColor: homeScroll.highlightColor
            radius: 16
            implicitHeight: errRow.implicitHeight + 20

            RowLayout {
                id: errRow
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                AppIcon {
                    name: "alert"
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                    color: homeScroll.semanticColor(homeScroll.dangerColor)
                }

                Label {
                    Layout.fillWidth: true
                    text: backend.homeError
                    color: homeScroll.fgColor
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignLeft
                }

                Button {
                    id: retryHomeBtn
                    text: qsTr("Retry")
                    focusPolicy: Qt.NoFocus
                    leftPadding: 14
                    rightPadding: 14
                    topPadding: 6
                    bottomPadding: 6
                    scale: retryHomeBtn.pressed ? 0.95 : 1.0
                    Behavior on scale { NumberAnimation { duration: 90 } }
                    onClicked: backend.refreshHome()
                    background: Rectangle {
                        z: 0
                        implicitWidth: 66
                        implicitHeight: 30
                        radius: 15
                        color: retryHomeBtn.down
                            ? Qt.darker(homeScroll.accentColor, 1.12)
                            : (retryHomeBtn.hovered ? Qt.lighter(homeScroll.accentColor, 1.08) : homeScroll.accentColor)
                        Behavior on color { ColorAnimation { duration: 120 } }
                    }
                    contentItem: Label {
                        z: 1
                        text: retryHomeBtn.text
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: homeScroll.accentFgColor
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }

        // =========================================================================
        // Signature Floating Bento OS Mosaic (Apple Widgets style)
        // Left: 2x2 Featured Hero Stage | Right: Continue/Quick Pick + Genres + Status
        // =========================================================================
        RowLayout {
            Layout.fillWidth: true
            visible: homeScroll.heroItems.length > 0
            spacing: 16

            HeroSpotlight {
                id: heroStage
                Layout.fillWidth: true
                Layout.minimumWidth: homeScroll.width >= 920 ? 440 : 200
                Layout.preferredWidth: homeScroll.width >= 920 ? Math.round((homeScroll.width - homeScroll.pad * 2 - 16) * 0.61) : -1
                implicitHeight: homeScroll.width >= 920 ? 416 : (homeScroll.width >= 760 ? 356 : 332)
                Layout.preferredHeight: implicitHeight
                activeWindow: homeScroll.activePage
                items: homeScroll.heroItems
                rightToLeft: homeScroll.rightToLeft
                glassEffects: homeScroll.glassEffects
                isLight: homeScroll.isLight
                backdropItem: homeScroll.backdropItem
                surfaceColor: homeScroll.surfaceColor
                accentColor: homeScroll.accentColor
                accentFgColor: homeScroll.accentFgColor
                fgColor: homeScroll.fgColor
                borderColor: homeScroll.borderColor
                subtleColor: homeScroll.subtleColor
                highlightColor: homeScroll.highlightColor
                cardRadius: 24
                onActiveArtworkChanged: function(url) { homeScroll.heroArtworkChanged(url) }
                onOpenAnimeFrom: function(id, src) {
                    homeScroll.openAnimeFrom(id, src)
                    homeScroll.openAnime(id)
                }
                onToggleLibrary: function(id) { backend.toggleLibrary(id) }
            }

            // Right Modular Bento Widget Column (desktop >= 920px, strictly locked width!)
            ColumnLayout {
                visible: homeScroll.width >= 920
                Layout.fillWidth: false
                Layout.minimumWidth: 388
                Layout.maximumWidth: 388
                Layout.preferredWidth: 388
                Layout.preferredHeight: heroStage.implicitHeight
                spacing: 16

                // Top Widget: Live Continue Watching OR Quick Pick (#2 featured)
                GlassSurface {
                    id: topWidget
                    readonly property bool hasContinue: backend.continueWatching && backend.continueWatching.length > 0
                    readonly property var cwItem: hasContinue ? backend.continueWatching[0] : null
                    readonly property var pickItem: (homeScroll.heroItems && homeScroll.heroItems.length > 1)
                        ? homeScroll.heroItems[1]
                        : (homeScroll.heroItems && homeScroll.heroItems.length > 0 ? homeScroll.heroItems[0] : null)
                    readonly property var displayItem: hasContinue ? cwItem : pickItem
                    readonly property string thumbUrl: displayItem ? (displayItem.localCoverUrl || "") : ""

                    Layout.fillWidth: true
                    Layout.preferredHeight: 200
                    radius: 22
                    glassEnabled: homeScroll.glassEffects
                    isLight: homeScroll.isLight
                    backdropItem: homeScroll.backdropItem
                    elevated: true
                    interactive: true
                    surfaceColor: homeScroll.surfaceColor
                    borderColor: twMouse.containsMouse
                        ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.16) : Qt.rgba(1, 1, 1, 0.28))
                        : homeScroll.borderColor
                    highlightColor: homeScroll.highlightColor
                    fillOpacity: homeScroll.isLight ? 0.84 : 0.72
                    scale: twMouse.pressed ? 0.975 : (twMouse.containsMouse ? 1.012 : 1.0)
                    transform: Translate {
                        y: twMouse.pressed ? 0 : (twMouse.containsMouse ? -3 : 0)
                        Behavior on y { SpringAnimation { spring: 4.6; damping: 0.38; mass: 0.75 } }
                    }
                    transformOrigin: Item.Center
                    Behavior on scale { SpringAnimation { spring: 4.6; damping: 0.38; mass: 0.75 } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 16

                        // Concentric rounded artwork tile (22 - 14 = 8..12)
                        RoundedImage {
                            Layout.preferredWidth: 116
                            Layout.fillHeight: true
                            source: topWidget.thumbUrl
                            radius: 13
                            sourceWidth: 180
                            sourceHeight: 256
                            fadeIn: false
                            placeholderColor: Qt.rgba(homeScroll.fgColor.r, homeScroll.fgColor.g, homeScroll.fgColor.b, 0.06)
                            rimWidth: 0.5
                            rimColor: Qt.rgba(1, 1, 1, homeScroll.isLight ? 0.25 : 0.16)
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 6

                            Label {
                                text: topWidget.hasContinue ? qsTr("Continue watching") : qsTr("Quick pick")
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                font.capitalization: Font.AllUppercase
                                font.letterSpacing: 1.0
                                color: homeScroll.subtleColor
                                horizontalAlignment: Text.AlignLeft
                            }

                            Label {
                                Layout.fillWidth: true
                                text: topWidget.displayItem
                                    ? (topWidget.hasContinue ? (topWidget.displayItem.animeTitle || "") : (topWidget.displayItem.displayTitle || ""))
                                    : ""
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                                font.letterSpacing: -0.3
                                color: homeScroll.fgColor
                                maximumLineCount: 2
                                wrapMode: Text.WordWrap
                                elide: Text.ElideRight
                                lineHeight: 1.12
                                horizontalAlignment: Text.AlignLeft
                            }

                            Label {
                                Layout.fillWidth: true
                                text: {
                                    if (!topWidget.displayItem)
                                        return ""
                                    if (topWidget.hasContinue) {
                                        return qsTr("Episode %1").arg(topWidget.displayItem.episodeNumber || 1)
                                             + " · " + backend.formatDuration(topWidget.displayItem.positionMs || 0)
                                    }
                                    const p = []
                                    if (topWidget.displayItem.seasonYear > 0) p.push(String(topWidget.displayItem.seasonYear))
                                    if (topWidget.displayItem.episodes > 0) p.push(qsTr("%1 ep").arg(topWidget.displayItem.episodes))
                                    if (topWidget.displayItem.averageScore > 0)
                                        p.push("★ " + (topWidget.displayItem.averageScore / 10.0).toLocaleString(Qt.locale(), 'f', 1))
                                    return p.join(" · ")
                                }
                                font.pixelSize: 12
                                color: homeScroll.subtleColor
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignLeft
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: !topWidget.hasContinue && text.length > 0
                                text: topWidget.displayItem && topWidget.displayItem.synopsis ? topWidget.displayItem.synopsis : ""
                                font.pixelSize: 12
                                lineHeight: 1.32
                                color: Qt.rgba(homeScroll.fgColor.r, homeScroll.fgColor.g, homeScroll.fgColor.b, homeScroll.isLight ? 0.50 : 0.48)
                                maximumLineCount: 2
                                wrapMode: Text.WordWrap
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignLeft
                            }

                            Item { Layout.fillHeight: true }

                            // Progress bar if continuing; otherwise subtle action capsule
                            Rectangle {
                                visible: topWidget.hasContinue
                                Layout.fillWidth: true
                                Layout.preferredHeight: 5
                                radius: 2.5
                                color: Qt.rgba(homeScroll.fgColor.r, homeScroll.fgColor.g, homeScroll.fgColor.b, 0.14)

                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    radius: 2.5
                                    width: parent.width * Math.max(0.04, Math.min(1.0, topWidget.cwItem ? (topWidget.cwItem.progress || 0) : 0))
                                    color: homeScroll.accentColor
                                }
                            }

                            RowLayout {
                                visible: !topWidget.hasContinue
                                spacing: 6

                                Rectangle {
                                    radius: 14
                                    implicitWidth: qpRow.implicitWidth + 20
                                    implicitHeight: 28
                                    color: homeScroll.isLight ? homeScroll.fgColor : "#ffffff"

                                    RowLayout {
                                        id: qpRow
                                        anchors.centerIn: parent
                                        spacing: 5

                                        AppIcon {
                                            name: "play"
                                            filled: true
                                            Layout.preferredWidth: 10
                                            Layout.preferredHeight: 10
                                            color: homeScroll.isLight ? "#ffffff" : "#0a0a0c"
                                        }

                                        Label {
                                            text: qsTr("Open")
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                            color: homeScroll.isLight ? "#ffffff" : "#0a0a0c"
                                        }
                                    }
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: twMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: homeScroll.openItemFromTopWidget(topWidget.displayItem, topWidget)
                    }
                }

                // Bottom Split Widgets: Genres 2x2 + At a glance status
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 16

                    // Genres Widget
                    GlassSurface {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 22
                        glassEnabled: homeScroll.glassEffects
                        isLight: homeScroll.isLight
                        backdropItem: homeScroll.backdropItem
                        elevated: true
                        interactive: true
                        surfaceColor: homeScroll.surfaceColor
                        borderColor: homeScroll.borderColor
                        highlightColor: homeScroll.highlightColor
                        fillOpacity: homeScroll.isLight ? 0.84 : 0.72

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 10

                            Label {
                                text: qsTr("Genres")
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                font.capitalization: Font.AllUppercase
                                font.letterSpacing: 1.0
                                color: homeScroll.subtleColor
                                horizontalAlignment: Text.AlignLeft
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                columns: 2
                                rowSpacing: 8
                                columnSpacing: 8

                                Repeater {
                                    model: [
                                        { label: qsTr("Romance"), query: "Romance", icon: "bookmark" },
                                        { label: qsTr("Isekai"), query: "Isekai", icon: "external" },
                                        { label: qsTr("Fantasy"), query: "Fantasy", icon: "star" },
                                        { label: qsTr("Newly Released"), query: "Newly Released", icon: "clock" }
                                    ]
                                    delegate: Rectangle {
                                        id: gTile
                                        required property var modelData
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        radius: 13
                                        color: gMouse.containsMouse
                                            ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.13))
                                            : (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.035) : Qt.rgba(1, 1, 1, 0.055))
                                        border.width: 1
                                        border.color: gMouse.containsMouse
                                            ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.22))
                                            : (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.09))
                                        scale: gMouse.pressed ? 0.94 : 1.0
                                        Behavior on color { ColorAnimation { duration: 120 } }
                                        Behavior on border.color { ColorAnimation { duration: 120 } }
                                        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutQuint } }

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 4
                                            anchors.rightMargin: 4
                                            anchors.topMargin: 6
                                            anchors.bottomMargin: 6
                                            spacing: 3

                                            Item { Layout.fillHeight: true }

                                            AppIcon {
                                                Layout.alignment: Qt.AlignHCenter
                                                name: modelData.icon
                                                Layout.preferredWidth: 13
                                                Layout.preferredHeight: 13
                                                color: gMouse.containsMouse ? homeScroll.fgColor : homeScroll.subtleColor
                                                opacity: gMouse.containsMouse ? 0.95 : 0.72
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                text: modelData.label
                                                font.pixelSize: modelData.label.length > 10 ? 10 : 12
                                                font.weight: Font.Medium
                                                color: homeScroll.fgColor
                                                horizontalAlignment: Text.AlignHCenter
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 2
                                                lineHeight: 1.05
                                                elide: Text.ElideRight
                                            }

                                            Item { Layout.fillHeight: true }
                                        }

                                        MouseArea {
                                            id: gMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                homeScroll.openGenreFrom(modelData.query, gTile)
                                                homeScroll.openGenre(modelData.query)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // At a glance Control-Center Mini-Widget
                    GlassSurface {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 22
                        glassEnabled: homeScroll.glassEffects
                        isLight: homeScroll.isLight
                        backdropItem: homeScroll.backdropItem
                        elevated: true
                        interactive: true
                        surfaceColor: homeScroll.surfaceColor
                        borderColor: homeScroll.borderColor
                        highlightColor: homeScroll.highlightColor
                        fillOpacity: homeScroll.isLight ? 0.84 : 0.72

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("At a glance")
                                    font.pixelSize: 10
                                    font.weight: Font.DemiBold
                                    font.capitalization: Font.AllUppercase
                                    font.letterSpacing: 1.0
                                    color: homeScroll.subtleColor
                                    horizontalAlignment: Text.AlignLeft
                                }

                                Rectangle {
                                    id: refMiniBtn
                                    Layout.preferredWidth: 28
                                    Layout.preferredHeight: 28
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    radius: 14
                                    color: refMiniMouse.containsMouse
                                        ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.14))
                                        : "transparent"
                                    opacity: backend.homeLoading ? 0.65 : 1.0
                                    scale: refMiniMouse.pressed ? 0.88 : 1.0
                                    Behavior on scale { SpringAnimation { spring: 5.0; damping: 0.36; mass: 0.7 } }
                                    Behavior on opacity { NumberAnimation { duration: 140 } }

                                    AppIcon {
                                        id: refMiniIcon
                                        anchors.centerIn: parent
                                        name: "refresh"
                                        width: 13
                                        height: 13
                                        color: refMiniMouse.containsMouse ? homeScroll.fgColor : homeScroll.subtleColor
                                        RotationAnimation on rotation {
                                            from: 0
                                            to: 360
                                            duration: 820
                                            loops: Animation.Infinite
                                            running: homeScroll.activePage && backend.homeLoading
                                            onRunningChanged: {
                                                if (!running)
                                                    refMiniIcon.rotation = 0
                                            }
                                        }
                                    }

                                    ToolTip.visible: refMiniMouse.containsMouse
                                    ToolTip.delay: 360
                                    ToolTip.text: backend.homeLoading ? qsTr("Refreshing…") : qsTr("Refresh")

                                    MouseArea {
                                        id: refMiniMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !backend.homeLoading
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.refreshHome()
                                    }
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                columns: 2
                                rowSpacing: 8
                                columnSpacing: 8

                                // Saved tile
                                Rectangle {
                                    id: savedTile
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    radius: 13
                                    color: sTileMouse.containsMouse
                                        ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.12))
                                        : (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.035) : Qt.rgba(1, 1, 1, 0.055))
                                    border.width: 1
                                    border.color: sTileMouse.containsMouse
                                        ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.20))
                                        : (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.08))
                                    scale: sTileMouse.pressed ? 0.94 : 1.0
                                    Behavior on color { ColorAnimation { duration: 120 } }
                                    Behavior on scale { NumberAnimation { duration: 90 } }

                                    ColumnLayout {
                                        anchors.centerIn: parent
                                        spacing: 3

                                        AppIcon {
                                            Layout.alignment: Qt.AlignHCenter
                                            name: "library"
                                            Layout.preferredWidth: 14
                                            Layout.preferredHeight: 14
                                            color: homeScroll.subtleColor
                                            opacity: 0.78
                                        }

                                        Label {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: String(backend.library.length)
                                            font.pixelSize: 22
                                            font.weight: Font.DemiBold
                                            color: homeScroll.fgColor
                                        }

                                        Label {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: qsTr("Saved")
                                            font.pixelSize: 11
                                            color: homeScroll.subtleColor
                                        }
                                    }

                                    MouseArea {
                                        id: sTileMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            homeScroll.openLibraryFrom(savedTile)
                                            homeScroll.openLibrary()
                                        }
                                    }
                                }

                                // Active downloads tile
                                Rectangle {
                                    id: dlTile
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    radius: 13
                                    color: dTileMouse.containsMouse
                                        ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.12))
                                        : (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.035) : Qt.rgba(1, 1, 1, 0.055))
                                    border.width: 1
                                    border.color: dTileMouse.containsMouse
                                        ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.20))
                                        : (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.08))
                                    scale: dTileMouse.pressed ? 0.94 : 1.0
                                    Behavior on color { ColorAnimation { duration: 120 } }
                                    Behavior on scale { NumberAnimation { duration: 90 } }

                                    Rectangle {
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.margins: 9
                                        width: 6
                                        height: 6
                                        radius: 3
                                        visible: homeScroll.activeDownloadsCount > 0
                                        color: homeScroll.successColor
                                    }

                                    ColumnLayout {
                                        anchors.centerIn: parent
                                        spacing: 3

                                        AppIcon {
                                            Layout.alignment: Qt.AlignHCenter
                                            name: "downloads"
                                            Layout.preferredWidth: 14
                                            Layout.preferredHeight: 14
                                            color: homeScroll.activeDownloadsCount > 0 ? homeScroll.accentColor : homeScroll.subtleColor
                                            opacity: homeScroll.activeDownloadsCount > 0 ? 1.0 : 0.78
                                        }

                                        Label {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: String(homeScroll.activeDownloadsCount)
                                            font.pixelSize: 22
                                            font.weight: Font.DemiBold
                                            color: homeScroll.activeDownloadsCount > 0 ? homeScroll.accentColor : homeScroll.fgColor
                                        }

                                        Label {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: qsTr("Active")
                                            font.pixelSize: 11
                                            color: homeScroll.subtleColor
                                        }
                                    }

                                    MouseArea {
                                        id: dTileMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            homeScroll.openDownloadsFrom(dlTile)
                                            homeScroll.openDownloads()
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Cold-start loading card
        GlassSurface {
            Layout.fillWidth: true
            Layout.preferredHeight: 240
            visible: homeScroll.heroItems.length === 0 && backend.homeLoading
            radius: 22
            glassEnabled: homeScroll.glassEffects
            isLight: homeScroll.isLight
            backdropItem: homeScroll.backdropItem
            surfaceColor: homeScroll.surfaceColor
            borderColor: homeScroll.borderColor
            highlightColor: homeScroll.highlightColor

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 10

                BusyIndicator {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    padding: 0
                    running: homeScroll.activePage && parent.parent.visible
                }

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Loading featured anime…")
                    color: homeScroll.subtleColor
                    font.pixelSize: 13
                }
            }
        }

        // Continue watching (concentric rounded horizontal glass cards)
        ColumnLayout {
            Layout.fillWidth: true
            visible: backend.continueWatching.length > 0
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("Continue watching")
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.4
                    color: homeScroll.fgColor
                    horizontalAlignment: Text.AlignLeft
                }

                Label {
                    text: String(backend.continueWatching.length)
                    font.pixelSize: 14
                    font.weight: Font.Medium
                    color: homeScroll.subtleColor
                    opacity: 0.72
                }

                Item { Layout.fillWidth: true }

                RowLayout {
                    visible: backend.continueWatching.length > 1
                    spacing: 6

                    CarouselArrowButton {
                        id: cwPrevBtn
                        canScroll: continueList.contentX > 1
                        iconName: homeScroll.rightToLeft ? "chevronRight" : "chevronLeft"
                        onTriggered: homeScroll.scrollHorizontal(continueList, cwScrollAnim, -320)
                    }

                    CarouselArrowButton {
                        id: cwNextBtn
                        canScroll: continueList.contentX < Math.max(0, continueList.contentWidth - continueList.width) - 1
                        iconName: homeScroll.rightToLeft ? "chevronLeft" : "chevronRight"
                        onTriggered: homeScroll.scrollHorizontal(continueList, cwScrollAnim, 320)
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 122

                ListView {
                    id: continueList
                    anchors.fill: parent
                    orientation: ListView.Horizontal
                    spacing: 16
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    flickDeceleration: 2400
                    maximumFlickVelocity: 3200
                    cacheBuffer: 200
                    model: backend.continueWatching

                    NumberAnimation {
                        id: cwScrollAnim
                        target: continueList
                        property: "contentX"
                        duration: 260
                        easing.type: Easing.OutQuint
                    }

                    delegate: GlassSurface {
                        id: cwCard
                        required property var modelData
                        width: 292
                        height: 112
                        y: Math.round((continueList.height - height) / 2)
                        radius: 16
                        glassEnabled: homeScroll.glassEffects
                        isLight: homeScroll.isLight
                        backdropItem: homeScroll.backdropItem
                        surfaceColor: homeScroll.surfaceColor
                        borderColor: cwMouse.containsMouse
                            ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.16) : Qt.rgba(1, 1, 1, 0.24))
                            : homeScroll.borderColor
                        highlightColor: homeScroll.highlightColor
                        fillOpacity: homeScroll.isLight ? 0.78 : 0.56
                        scale: cwMouse.pressed ? 0.98 : 1.0
                        transform: Translate {
                            y: cwMouse.pressed ? 0 : (cwMouse.containsMouse ? -2 : 0)
                            Behavior on y { NumberAnimation { duration: 160; easing.type: Easing.OutQuint } }
                        }
                        Behavior on scale { NumberAnimation { duration: 110; easing.type: Easing.OutQuint } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 12

                            // Concentric rounded 8px thumbnail (outer 16px - padding 8px = 8px!)
                            Item {
                                Layout.preferredWidth: 68
                                Layout.fillHeight: true

                                RoundedImage {
                                    anchors.fill: parent
                                    source: cwCard.modelData.localCoverUrl || ""
                                    radius: 8
                                    sourceWidth: 96
                                    sourceHeight: 144
                                    fadeIn: false
                                    placeholderColor: homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.06)
                                }

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 30
                                    height: 30
                                    radius: 15
                                    color: Qt.rgba(0.06, 0.06, 0.08, 0.60)
                                    border.color: Qt.rgba(1, 1, 1, 0.30)
                                    border.width: 1
                                    opacity: cwMouse.containsMouse ? 1.0 : 0.0
                                    scale: cwMouse.containsMouse ? 1.0 : 0.85
                                    Behavior on opacity { NumberAnimation { duration: 140 } }
                                    Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutQuint } }

                                    AppIcon {
                                        anchors.centerIn: parent
                                        anchors.horizontalCenterOffset: 1
                                        name: "play"
                                        filled: true
                                        width: 11
                                        height: 11
                                        color: "#ffffff"
                                    }
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 8
                                    color: "transparent"
                                    border.width: 1
                                    border.color: homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.12)
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.topMargin: 2
                                Layout.bottomMargin: 2
                                Layout.rightMargin: 4
                                spacing: 4

                                Label {
                                    Layout.fillWidth: true
                                    text: cwCard.modelData.animeTitle || ""
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    color: homeScroll.fgColor
                                    maximumLineCount: 2
                                    wrapMode: Text.WordWrap
                                    elide: Text.ElideRight
                                    lineHeight: 1.12
                                    horizontalAlignment: Text.AlignLeft
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Episode %1").arg(cwCard.modelData.episodeNumber)
                                    font.pixelSize: 11
                                    color: homeScroll.subtleColor
                                    horizontalAlignment: Text.AlignLeft
                                }

                                Item { Layout.fillHeight: true }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 3
                                    radius: 1.5
                                    color: Qt.rgba(homeScroll.fgColor.r, homeScroll.fgColor.g, homeScroll.fgColor.b, 0.14)

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        width: parent.width * Math.max(0, Math.min(1, cwCard.modelData.progress || 0))
                                        radius: 1.5
                                        color: homeScroll.accentColor
                                        Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: cwCard.modelData.durationMs > 0
                                        ? qsTr("%1 / %2")
                                            .arg(backend.formatDuration(cwCard.modelData.positionMs))
                                            .arg(backend.formatDuration(cwCard.modelData.durationMs))
                                        : qsTr("Resume")
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    color: homeScroll.subtleColor
                                    horizontalAlignment: Text.AlignLeft
                                }
                            }
                        }

                        MouseArea {
                            id: cwMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                homeScroll.openAnimeFrom(cwCard.modelData.animeId, cwCard)
                                homeScroll.openAnime(cwCard.modelData.animeId)
                            }
                        }
                    }
                }

                WheelHandler {
                    onWheel: function(event) {
                        if (Math.abs(event.angleDelta.x) > Math.abs(event.angleDelta.y)) {
                            homeScroll.scrollHorizontal(continueList, cwScrollAnim, -event.angleDelta.x * 1.4)
                            event.accepted = true
                        } else if (event.modifiers & Qt.ShiftModifier) {
                            homeScroll.scrollHorizontal(continueList, cwScrollAnim, -event.angleDelta.y * 1.4)
                            event.accepted = true
                        }
                    }
                }
            }
        }

        // Trending now horizontal shelf
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("Trending now")
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.3
                    color: homeScroll.fgColor
                    horizontalAlignment: Text.AlignLeft
                }

                Label {
                    visible: backend.trending.length > 0
                    text: String(backend.trending.length)
                    font.pixelSize: 14
                    font.weight: Font.Medium
                    color: homeScroll.subtleColor
                    opacity: 0.72
                }

                Item { Layout.fillWidth: true }

                BusyIndicator {
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 24
                    padding: 0
                    running: homeScroll.activePage && backend.homeLoading && backend.trending.length === 0
                    visible: running
                }

                RowLayout {
                    visible: backend.trending.length > 0
                    spacing: 6

                    CarouselArrowButton {
                        id: trPrevBtn
                        canScroll: trendingList.contentX > 1
                        iconName: homeScroll.rightToLeft ? "chevronRight" : "chevronLeft"
                        onTriggered: homeScroll.scrollHorizontal(trendingList, trScrollAnim, -540)
                    }

                    CarouselArrowButton {
                        id: trNextBtn
                        canScroll: trendingList.contentX < Math.max(0, trendingList.contentWidth - trendingList.width) - 1
                        iconName: homeScroll.rightToLeft ? "chevronLeft" : "chevronRight"
                        onTriggered: homeScroll.scrollHorizontal(trendingList, trScrollAnim, 540)
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 314
                visible: backend.trending.length > 0

                ListView {
                    id: trendingList
                    anchors.fill: parent
                    orientation: ListView.Horizontal
                    spacing: 16
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    flickDeceleration: 2400
                    maximumFlickVelocity: 3200
                    cacheBuffer: 200
                    model: backend.trending

                    NumberAnimation {
                        id: trScrollAnim
                        target: trendingList
                        property: "contentX"
                        duration: 260
                        easing.type: Easing.OutQuint
                    }

                    delegate: AnimePosterCard {
                        id: trPosterCard
                        required property var modelData
                        width: 170
                        height: 294
                        y: Math.round((trendingList.height - height) / 2)
                        animeData: modelData
                        glassEffects: homeScroll.glassEffects
                        isLight: homeScroll.isLight
                        backdropItem: homeScroll.backdropItem
                        surfaceColor: homeScroll.surfaceColor
                        hoverColor: homeScroll.hoverColor
                        accentColor: homeScroll.accentColor
                        accentFgColor: homeScroll.accentFgColor
                        fgColor: homeScroll.fgColor
                        borderColor: homeScroll.borderColor
                        subtleColor: homeScroll.subtleColor
                        highlightColor: homeScroll.highlightColor
                        cardRadius: 14
                        onClicked: {
                            homeScroll.openAnimeFrom(modelData.anilistId, trPosterCard.posterItem)
                            homeScroll.openAnime(modelData.anilistId)
                        }
                    }
                }

                WheelHandler {
                    onWheel: function(event) {
                        if (Math.abs(event.angleDelta.x) > Math.abs(event.angleDelta.y)) {
                            homeScroll.scrollHorizontal(trendingList, trScrollAnim, -event.angleDelta.x * 1.4)
                            event.accepted = true
                        } else if (event.modifiers & Qt.ShiftModifier) {
                            homeScroll.scrollHorizontal(trendingList, trScrollAnim, -event.angleDelta.y * 1.4)
                            event.accepted = true
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: backend.trending.length === 0 && !backend.homeLoading
                text: qsTr("No trending titles loaded yet.")
                color: homeScroll.subtleColor
                font.pixelSize: 13
                horizontalAlignment: Text.AlignLeft
            }
        }

        // This season responsive poster grid
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("This season")
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.3
                    color: homeScroll.fgColor
                    horizontalAlignment: Text.AlignLeft
                }

                Label {
                    visible: backend.seasonal.length > 0
                    text: String(backend.seasonal.length)
                    font.pixelSize: 14
                    font.weight: Font.Medium
                    color: homeScroll.subtleColor
                    opacity: 0.72
                }

                Item { Layout.fillWidth: true }
            }

            GridLayout {
                Layout.fillWidth: true
                visible: backend.seasonal.length > 0
                columns: Math.max(2, Math.floor((homeColumn.width + 16) / 186))
                columnSpacing: 16
                rowSpacing: 22

                Repeater {
                    model: backend.seasonal
                    delegate: AnimePosterCard {
                        id: seaPosterCard
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 296
                        animeData: modelData
                        glassEffects: homeScroll.glassEffects
                        isLight: homeScroll.isLight
                        backdropItem: homeScroll.backdropItem
                        surfaceColor: homeScroll.surfaceColor
                        hoverColor: homeScroll.hoverColor
                        accentColor: homeScroll.accentColor
                        accentFgColor: homeScroll.accentFgColor
                        fgColor: homeScroll.fgColor
                        borderColor: homeScroll.borderColor
                        subtleColor: homeScroll.subtleColor
                        highlightColor: homeScroll.highlightColor
                        cardRadius: 14
                        onClicked: {
                            homeScroll.openAnimeFrom(modelData.anilistId, seaPosterCard.posterItem)
                            homeScroll.openAnime(modelData.anilistId)
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: backend.seasonal.length === 0 && !backend.homeLoading
                text: qsTr("No seasonal titles loaded yet. Press Refresh to try again.")
                color: homeScroll.subtleColor
                font.pixelSize: 13
                horizontalAlignment: Text.AlignLeft
            }
        }

        // Recent history — macOS inset-hairline grouped glass list
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 12
            visible: backend.watchHistory.length > 0

            RowLayout {
                Layout.fillWidth: true

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Recent history")
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.3
                    color: homeScroll.fgColor
                    horizontalAlignment: Text.AlignLeft
                }

                Button {
                    id: viewAllBtn
                    text: qsTr("View all")
                    focusPolicy: Qt.NoFocus
                    leftPadding: 10
                    rightPadding: 10
                    topPadding: 4
                    bottomPadding: 4
                    onClicked: {
                        homeScroll.openHistoryFrom(viewAllBtn)
                        homeScroll.openHistory()
                    }
                    background: Rectangle {
                        z: 0
                        implicitWidth: 68
                        implicitHeight: 28
                        radius: 14
                        color: viewAllBtn.hovered ? homeScroll.hoverColor : "transparent"
                        Behavior on color { ColorAnimation { duration: 120 } }
                    }
                    contentItem: Label {
                        z: 1
                        text: viewAllBtn.text
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: homeScroll.semanticColor(homeScroll.accentColor)
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }

            GlassSurface {
                Layout.fillWidth: true
                radius: 18
                glassEnabled: homeScroll.glassEffects
                isLight: homeScroll.isLight
                backdropItem: homeScroll.backdropItem
                surfaceColor: homeScroll.surfaceColor
                borderColor: homeScroll.borderColor
                highlightColor: homeScroll.highlightColor
                fillOpacity: homeScroll.isLight ? 0.76 : 0.56
                implicitHeight: histCol.implicitHeight + 10

                ColumnLayout {
                    id: histCol
                    anchors.fill: parent
                    anchors.margins: 5
                    spacing: 0

                    Repeater {
                        model: backend.watchHistory.slice(0, 4)
                        delegate: Item {
                            id: histRow
                            required property var modelData
                            required property int index
                            readonly property bool isLast: index === Math.min(4, backend.watchHistory.length) - 1
                            Layout.fillWidth: true
                            Layout.preferredHeight: 56

                            Rectangle {
                                anchors.fill: parent
                                radius: 12
                                color: histMouse.containsMouse
                                    ? (homeScroll.isLight ? Qt.rgba(0, 0, 0, 0.045) : Qt.rgba(1, 1, 1, 0.06))
                                    : "transparent"
                                Behavior on color { ColorAnimation { duration: 120 } }
                            }

                            Rectangle {
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 54
                                anchors.rightMargin: 12
                                height: 1
                                visible: !histRow.isLast && !histMouse.containsMouse
                                color: Qt.rgba(homeScroll.fgColor.r, homeScroll.fgColor.g, homeScroll.fgColor.b, 0.07)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 12
                                spacing: 12

                                RoundedImage {
                                    Layout.preferredWidth: 30
                                    Layout.preferredHeight: 42
                                    source: histRow.modelData.localCoverUrl || ""
                                    radius: 6
                                    sourceWidth: 48
                                    sourceHeight: 68
                                    fadeIn: false
                                    placeholderColor: Qt.rgba(homeScroll.fgColor.r, homeScroll.fgColor.g, homeScroll.fgColor.b, 0.06)
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("%1 — Episode %2")
                                        .arg(histRow.modelData.animeTitle || "")
                                        .arg(histRow.modelData.episodeNumber)
                                    color: homeScroll.fgColor
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignLeft
                                }

                                Label {
                                    text: histRow.modelData.watched
                                        ? qsTr("Watched")
                                        : backend.formatDuration(histRow.modelData.positionMs)
                                    color: histRow.modelData.watched
                                        ? homeScroll.semanticColor(homeScroll.successColor)
                                        : homeScroll.subtleColor
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }

                                AppIcon {
                                    name: homeScroll.rightToLeft ? "chevronLeft" : "chevronRight"
                                    Layout.preferredWidth: 12
                                    Layout.preferredHeight: 12
                                    color: homeScroll.subtleColor
                                    opacity: histMouse.containsMouse ? 0.90 : 0.40
                                    Behavior on opacity { NumberAnimation { duration: 120 } }
                                }
                            }

                            MouseArea {
                                id: histMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    homeScroll.openAnimeFrom(histRow.modelData.animeId, histRow)
                                    homeScroll.openAnime(histRow.modelData.animeId)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
