import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

Flickable {
    id: detailsScroll
    property bool activePage: true
    property int topInset: 0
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

    signal backRequested()

    readonly property int episodesPerPage: 50
    property int episodePage: 0
    property bool episodeSortNewest: false
    property int episodeCursor: -1
    property bool synopsisExpanded: false

    readonly property int pad: width >= 760 ? 32 : 18
    readonly property bool useMultiEffect: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown

    readonly property var orderedEpisodes: {
        const list = backend.currentEpisodes || []
        if (!episodeSortNewest)
            return list
        const copy = list.slice()
        copy.reverse()
        return copy
    }
    readonly property int episodePageCount: Math.max(1, Math.ceil(orderedEpisodes.length / episodesPerPage))
    readonly property var visibleEpisodes: {
        const start = episodePage * episodesPerPage
        return orderedEpisodes.slice(start, start + episodesPerPage)
    }

    function semanticColor(c) {
        return detailsScroll.isLight ? Qt.darker(c, 1.30) : c
    }

    function resetForNewAnime() {
        detailsScroll.episodePage = 0
        detailsScroll.episodeCursor = -1
        detailsScroll.synopsisExpanded = false
        detailsScroll.contentY = 0
    }

    function episodeGlobalIndex(sliceIndex) {
        const orderedPos = detailsScroll.episodePage * detailsScroll.episodesPerPage + sliceIndex
        const total = (backend.currentEpisodes || []).length
        if (orderedPos < 0 || orderedPos >= total)
            return -1
        return detailsScroll.episodeSortNewest ? (total - 1 - orderedPos) : orderedPos
    }

    function episodeRangeLabel(pageIdx) {
        const total = (backend.currentEpisodes || []).length
        if (total === 0)
            return ""
        const startPos = pageIdx * detailsScroll.episodesPerPage
        const endPos = Math.min(total - 1, startPos + detailsScroll.episodesPerPage - 1)
        const firstNum = detailsScroll.episodeSortNewest ? (total - startPos) : (startPos + 1)
        const lastNum = detailsScroll.episodeSortNewest ? (total - endPos) : (endPos + 1)
        return firstNum === lastNum ? String(firstNum) : (firstNum + "–" + lastNum)
    }

    function moveSelection(delta) {
        if (detailsScroll.visibleEpisodes.length <= 0)
            return
        let epNext = detailsScroll.episodeCursor < 0 ? 0 : detailsScroll.episodeCursor + delta
        epNext = Math.max(0, Math.min(detailsScroll.visibleEpisodes.length - 1, epNext))
        detailsScroll.episodeCursor = epNext
        const globalIdx = detailsScroll.episodeGlobalIndex(epNext)
        if (globalIdx >= 0)
            backend.setSelectedEpisodeIndex(globalIdx)
    }

    function activateSelection() {
        if (detailsScroll.visibleEpisodes.length <= 0)
            return
        const sliceIdx = detailsScroll.episodeCursor >= 0 ? detailsScroll.episodeCursor : 0
        const globalIdx = detailsScroll.episodeGlobalIndex(sliceIdx)
        if (globalIdx >= 0)
            backend.openEpisodeReleases(globalIdx)
    }

    readonly property int primaryEpIndex: {
        const eps = backend.currentEpisodes || []
        for (let i = 0; i < eps.length; ++i) {
            if (!eps[i].watched)
                return i
        }
        return eps.length > 0 ? 0 : -1
    }

    Connections {
        target: backend
        function onCurrentAnimeChanged() {
            if (detailsScroll.episodePage >= detailsScroll.episodePageCount)
                detailsScroll.episodePage = 0
        }
    }

    clip: true
    contentWidth: width
    contentHeight: detailsColumn.implicitHeight + 56
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    ColumnLayout {
        id: detailsColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: 24

        // Full-bleed atmospheric banner rising seamlessly behind the floating top bar
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: detailsScroll.topInset > 0 ? 310 : (detailsScroll.width >= 760 ? 256 : 192)

            Rectangle {
                anchors.fill: parent
                color: detailsScroll.bgColor
            }

            Image {
                anchors.fill: parent
                source: (backend.currentAnime.localBannerUrl || backend.currentAnime.localCoverUrl) || ""
                sourceSize.width: 1120
                sourceSize.height: 440
                asynchronous: true
                cache: false
                fillMode: Image.PreserveAspectCrop
                opacity: status === Image.Ready
                    ? (backend.currentAnime.localBannerUrl ? (detailsScroll.isLight ? 0.55 : 0.72) : 0.28)
                    : 0.0
                Behavior on opacity { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
            }

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(detailsScroll.bgColor.r, detailsScroll.bgColor.g, detailsScroll.bgColor.b, detailsScroll.isLight ? 0.08 : 0.16) }
                    GradientStop { position: 0.52; color: Qt.rgba(detailsScroll.bgColor.r, detailsScroll.bgColor.g, detailsScroll.bgColor.b, detailsScroll.isLight ? 0.52 : 0.54) }
                    GradientStop { position: 0.88; color: Qt.rgba(detailsScroll.bgColor.r, detailsScroll.bgColor.g, detailsScroll.bgColor.b, 0.92) }
                    GradientStop { position: 1.0; color: detailsScroll.bgColor }
                }
            }

            RowLayout {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 28
                anchors.rightMargin: 28
                anchors.topMargin: detailsScroll.topInset > 0 ? (detailsScroll.topInset + 10) : 20
                spacing: 10

                Button {
                    id: detailsBackBtn
                    text: qsTr("Back")
                    focusPolicy: Qt.NoFocus
                    leftPadding: 13
                    rightPadding: 15
                    topPadding: 7
                    bottomPadding: 7
                    scale: detailsBackBtn.pressed ? 0.95 : 1.0
                    Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
                    onClicked: detailsScroll.backRequested()
                    background: GlassSurface {
                        z: 0
                        implicitWidth: 78
                        implicitHeight: 34
                        radius: 17
                        glassEnabled: detailsScroll.glassEffects
                        isLight: detailsScroll.isLight
                        backdropItem: detailsScroll.backdropItem
                        elevated: true
                        surfaceColor: detailsBackBtn.hovered ? detailsScroll.hoverColor : detailsScroll.surfaceColor
                        borderColor: detailsScroll.borderColor
                        highlightColor: detailsScroll.highlightColor
                        fillOpacity: detailsScroll.isLight ? 0.80 : 0.62
                    }
                    contentItem: RowLayout {
                        z: 1
                        spacing: 6
                        Item { Layout.fillWidth: true }
                        AppIcon {
                            name: detailsScroll.rightToLeft ? "chevronRight" : "back"
                            Layout.preferredWidth: 14
                            Layout.preferredHeight: 14
                            color: detailsScroll.fgColor
                        }
                        Label {
                            text: detailsBackBtn.text
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: detailsScroll.fgColor
                        }
                        Item { Layout.fillWidth: true }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }

                Item { Layout.fillWidth: true }

                BusyIndicator {
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    padding: 0
                    running: detailsScroll.activePage && backend.detailsLoading
                    visible: running
                }
            }
        }

        // Elevated Liquid Glass hero header sheet (outer 24 - pad 20 -> crisp 14px poster inside)
        GlassSurface {
            Layout.fillWidth: true
            Layout.leftMargin: detailsScroll.pad
            Layout.rightMargin: detailsScroll.pad
            Layout.topMargin: -80
            radius: 24
            glassEnabled: detailsScroll.glassEffects
            isLight: detailsScroll.isLight
            backdropItem: detailsScroll.backdropItem
            elevated: true
            surfaceColor: detailsScroll.surfaceColor
            borderColor: detailsScroll.borderColor
            highlightColor: detailsScroll.highlightColor
            fillOpacity: detailsScroll.isLight ? 0.76 : 0.58
            implicitHeight: metaRow.implicitHeight + 40

            RowLayout {
                id: metaRow
                anchors.fill: parent
                anchors.margins: 20
                spacing: detailsScroll.width >= 760 ? 24 : 16

                // Crisp 2:3 rounded cover art with anti-aliased MultiEffect mask
                Item {
                    Layout.preferredWidth: detailsScroll.width >= 760 ? 156 : 118
                    Layout.preferredHeight: detailsScroll.width >= 760 ? 232 : 176
                    Layout.alignment: Qt.AlignTop

                    RectangularShadow {
                        anchors.fill: parent
                        visible: detailsScroll.useMultiEffect
                        radius: 14
                        offset: Qt.vector2d(0, 10)
                        blur: 28
                        spread: -8
                        color: detailsScroll.isLight
                            ? Qt.rgba(29/255, 29/255, 31/255, 0.16)
                            : Qt.rgba(0, 0, 0, 0.42)
                    }

                    RoundedImage {
                        anchors.fill: parent
                        source: backend.currentAnime.localCoverUrl || ""
                        radius: 14
                        sourceWidth: 196
                        sourceHeight: 294
                        cacheImage: false
                        hasPlaceholder: true
                        placeholderColor: Qt.rgba(detailsScroll.fgColor.r, detailsScroll.fgColor.g, detailsScroll.fgColor.b, 0.06)
                        placeholderText: (backend.currentAnime.displayTitle || "?").charAt(0).toUpperCase()
                        placeholderTextColor: Qt.rgba(detailsScroll.fgColor.r, detailsScroll.fgColor.g, detailsScroll.fgColor.b, 0.22)
                        placeholderPixelSize: 40
                        rimWidth: 1
                        rimColor: detailsScroll.isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.18)
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: backend.currentAnime.displayTitle || qsTr("Select an anime.")
                        font.pixelSize: detailsScroll.width >= 760 ? 28 : 21
                        font.weight: Font.Bold
                        font.letterSpacing: -0.45
                        wrapMode: Text.WordWrap
                        lineHeight: 1.08
                        color: detailsScroll.fgColor
                        horizontalAlignment: Text.AlignLeft
                    }

                    Label {
                        Layout.fillWidth: true
                        text: backend.currentAnime.altTitle || ""
                        visible: text.length > 0
                        font.pixelSize: 13
                        color: detailsScroll.subtleColor
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignLeft
                    }

                    // Calm single dot-separated metadata line (no rainbow chips)
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        visible: !!(backend.currentAnime.averageScore > 0 || backend.currentAnime.seasonYear > 0 || backend.totalEpisodes > 0 || backend.currentAnime.format)

                        RowLayout {
                            visible: !!(backend.currentAnime.averageScore > 0)
                            spacing: 4

                            AppIcon {
                                name: "star"
                                filled: true
                                Layout.preferredWidth: 11
                                Layout.preferredHeight: 11
                                color: detailsScroll.subtleColor
                            }

                            Label {
                                text: qsTr("Score %1").arg(((backend.currentAnime.averageScore || 0) / 10.0).toLocaleString(Qt.locale(), 'f', 1))
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: detailsScroll.fgColor
                            }
                        }

                        Label {
                            visible: !!(backend.currentAnime.averageScore > 0 && (backend.currentAnime.seasonYear > 0 || backend.totalEpisodes > 0 || backend.currentAnime.format))
                            text: "·"
                            font.pixelSize: 12
                            color: detailsScroll.subtleColor
                            opacity: 0.55
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: detailsScroll.subtleColor
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignLeft
                            text: {
                                let parts = []
                                if (backend.currentAnime.seasonYear > 0)
                                    parts.push(String(backend.currentAnime.seasonYear))
                                if (backend.totalEpisodes > 0)
                                    parts.push(qsTr("%1 episodes").arg(backend.totalEpisodes))
                                if (backend.currentAnime.format)
                                    parts.push(backend.currentAnime.format)
                                const nae = backend.currentAnime.nextAiringEpisode
                                const nextEp = typeof nae === "number" ? nae : ((nae && nae.episode) ? Number(nae.episode) : 0)
                                if (nextEp > 0)
                                    parts.push(qsTr("Next: Ep %1").arg(nextEp))
                                return parts.join("  ·  ")
                            }
                        }
                    }

                    // Understated monochrome genre tags
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: !!(backend.currentAnime.genres && backend.currentAnime.genres.length > 0)

                        Repeater {
                            model: backend.currentAnime.genres || []
                            delegate: Rectangle {
                                required property string modelData
                                height: 22
                                width: gLbl.implicitWidth + 14
                                radius: 11
                                color: detailsScroll.isLight
                                    ? Qt.rgba(0, 0, 0, 0.05)
                                    : Qt.rgba(1, 1, 1, 0.07)

                                Label {
                                    id: gLbl
                                    anchors.centerIn: parent
                                    text: modelData
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    color: detailsScroll.subtleColor
                                }
                            }
                        }
                    }

                    // Capsule action buttons
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 10
                        visible: !!(backend.currentAnime.anilistId)

                        Button {
                            id: primaryWatchBtn
                            visible: detailsScroll.primaryEpIndex >= 0
                            text: {
                                const idx = detailsScroll.primaryEpIndex
                                const ep = (idx >= 0 && idx < backend.currentEpisodes.length) ? backend.currentEpisodes[idx] : null
                                if (!ep)
                                    return qsTr("Stream")
                                return ep.downloaded ? qsTr("Play Ep %1").arg(ep.number) : qsTr("Stream Ep %1").arg(ep.number)
                            }
                            focusPolicy: Qt.NoFocus
                            leftPadding: 18
                            rightPadding: 18
                            topPadding: 8
                            bottomPadding: 8
                            scale: primaryWatchBtn.pressed ? 0.96 : 1.0
                            Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
                            onClicked: {
                                const idx = detailsScroll.primaryEpIndex
                                if (idx < 0)
                                    return
                                const ep = backend.currentEpisodes[idx]
                                if (ep && (ep.downloaded || ep.downloading))
                                    backend.streamBestRelease(idx)
                                else
                                    backend.openEpisodeReleases(idx)
                            }
                            background: Rectangle {
                                z: 0
                                implicitWidth: 126
                                implicitHeight: 38
                                radius: 19
                                color: primaryWatchBtn.down
                                    ? Qt.darker(detailsScroll.accentColor, 1.12)
                                    : (primaryWatchBtn.hovered ? Qt.lighter(detailsScroll.accentColor, 1.08) : detailsScroll.accentColor)
                                Behavior on color { ColorAnimation { duration: 130 } }
                            }
                            contentItem: RowLayout {
                                z: 1
                                spacing: 6
                                Item { Layout.fillWidth: true }
                                AppIcon {
                                    name: "play"
                                    filled: true
                                    Layout.preferredWidth: 12
                                    Layout.preferredHeight: 12
                                    color: detailsScroll.accentFgColor
                                }
                                Label {
                                    text: primaryWatchBtn.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    color: detailsScroll.accentFgColor
                                }
                                Item { Layout.fillWidth: true }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }

                        Button {
                            id: saveLibraryBtn
                            objectName: "saveLibraryBtn"
                            text: backend.currentAnimeInLibrary ? qsTr("In library") : qsTr("Add to library")
                            focusPolicy: Qt.NoFocus
                            leftPadding: 16
                            rightPadding: 16
                            topPadding: 8
                            bottomPadding: 8
                            scale: saveLibraryBtn.pressed ? 0.96 : 1.0
                            Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }
                            onClicked: backend.toggleLibrary(backend.currentAnime.anilistId)
                            background: GlassSurface {
                                z: 0
                                implicitWidth: 122
                                implicitHeight: 38
                                radius: 19
                                glassEnabled: detailsScroll.glassEffects
                                isLight: detailsScroll.isLight
                                backdropItem: detailsScroll.backdropItem
                                surfaceColor: saveLibraryBtn.hovered ? detailsScroll.hoverColor : detailsScroll.surfaceColor
                                borderColor: backend.currentAnimeInLibrary
                                    ? detailsScroll.accentColor
                                    : detailsScroll.borderColor
                                highlightColor: detailsScroll.highlightColor
                                fillOpacity: detailsScroll.isLight ? 0.65 : 0.45
                            }
                            contentItem: RowLayout {
                                z: 1
                                spacing: 6
                                Item { Layout.fillWidth: true }
                                AppIcon {
                                    name: backend.currentAnimeInLibrary ? "check" : "bookmark"
                                    filled: backend.currentAnimeInLibrary
                                    Layout.preferredWidth: 12
                                    Layout.preferredHeight: 12
                                    color: backend.currentAnimeInLibrary ? detailsScroll.semanticColor(detailsScroll.accentColor) : detailsScroll.fgColor
                                }
                                Label {
                                    text: saveLibraryBtn.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    color: backend.currentAnimeInLibrary ? detailsScroll.semanticColor(detailsScroll.accentColor) : detailsScroll.fgColor
                                }
                                Item { Layout.fillWidth: true }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        spacing: 4
                        visible: !!(backend.currentAnime.synopsis && backend.currentAnime.synopsis.length > 0)

                        Label {
                            id: synopsisLbl
                            Layout.fillWidth: true
                            text: backend.currentAnime.synopsis || ""
                            wrapMode: Text.WordWrap
                            maximumLineCount: detailsScroll.synopsisExpanded ? 0 : 4
                            elide: Text.ElideRight
                            color: detailsScroll.subtleColor
                            font.pixelSize: 13
                            lineHeight: 1.44
                            horizontalAlignment: Text.AlignLeft
                        }

                        Label {
                            visible: synopsisLbl.truncated || detailsScroll.synopsisExpanded
                            text: detailsScroll.synopsisExpanded ? qsTr("Show less") : qsTr("Show more")
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: detailsScroll.semanticColor(detailsScroll.accentColor)

                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -4
                                cursorShape: Qt.PointingHandCursor
                                onClicked: detailsScroll.synopsisExpanded = !detailsScroll.synopsisExpanded
                            }
                        }
                    }
                }
            }
        }

        // Episodes section (macOS inset-hairline list)
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: detailsScroll.pad
            Layout.rightMargin: detailsScroll.pad
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("Episodes")
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    font.letterSpacing: -0.3
                    color: detailsScroll.fgColor
                    horizontalAlignment: Text.AlignLeft
                }

                Label {
                    visible: backend.episodeRange !== ""
                    text: backend.episodeRange
                    font.pixelSize: 14
                    font.weight: Font.Medium
                    color: detailsScroll.subtleColor
                    opacity: 0.72
                }

                Item { Layout.fillWidth: true }

                Button {
                    id: sortEpBtn
                    visible: detailsScroll.orderedEpisodes.length > 1
                    text: detailsScroll.episodeSortNewest ? qsTr("Newest first") : qsTr("Oldest first")
                    focusPolicy: Qt.NoFocus
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 6
                    bottomPadding: 6
                    scale: sortEpBtn.pressed ? 0.96 : 1.0
                    Behavior on scale { NumberAnimation { duration: 90 } }
                    onClicked: {
                        detailsScroll.episodeSortNewest = !detailsScroll.episodeSortNewest
                        detailsScroll.episodePage = 0
                        detailsScroll.episodeCursor = -1
                    }
                    background: GlassSurface {
                        z: 0
                        implicitWidth: 100
                        implicitHeight: 30
                        radius: 15
                        glassEnabled: detailsScroll.glassEffects
                        isLight: detailsScroll.isLight
                        backdropItem: detailsScroll.backdropItem
                        surfaceColor: sortEpBtn.hovered ? detailsScroll.hoverColor : detailsScroll.surfaceColor
                        borderColor: detailsScroll.borderColor
                        highlightColor: detailsScroll.highlightColor
                        fillOpacity: detailsScroll.isLight ? 0.72 : 0.56
                    }
                    contentItem: RowLayout {
                        z: 1
                        spacing: 5
                        Item { Layout.fillWidth: true }
                        AppIcon {
                            name: "sort"
                            Layout.preferredWidth: 12
                            Layout.preferredHeight: 12
                            color: detailsScroll.subtleColor
                        }
                        Label {
                            text: sortEpBtn.text
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: detailsScroll.fgColor
                        }
                        Item { Layout.fillWidth: true }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }

            // Pagination capsules
            Flow {
                Layout.fillWidth: true
                visible: detailsScroll.episodePageCount > 1
                spacing: 6

                Repeater {
                    model: detailsScroll.episodePageCount
                    delegate: Rectangle {
                        required property int index
                        readonly property bool active: index === detailsScroll.episodePage
                        height: 28
                        width: rangeLbl.implicitWidth + 20
                        radius: 14
                        color: active
                            ? detailsScroll.accentColor
                            : (rangeMouse.containsMouse
                                ? (detailsScroll.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.11))
                                : (detailsScroll.isLight ? Qt.rgba(0, 0, 0, 0.04) : Qt.rgba(1, 1, 1, 0.06)))
                        border.color: active ? "transparent" : detailsScroll.borderColor
                        border.width: active ? 0 : 1
                        scale: rangeMouse.pressed ? 0.94 : 1.0
                        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }
                        Behavior on scale { NumberAnimation { duration: 90 } }

                        Label {
                            id: rangeLbl
                            anchors.centerIn: parent
                            text: detailsScroll.episodeRangeLabel(index)
                            font.pixelSize: 11
                            font.weight: active ? Font.DemiBold : Font.Medium
                            color: active ? detailsScroll.accentFgColor : detailsScroll.fgColor
                        }

                        MouseArea {
                            id: rangeMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                detailsScroll.episodePage = index
                                detailsScroll.episodeCursor = -1
                            }
                        }
                    }
                }
            }

            // Full-height macOS inset-hairline episode list (NO 520px clip!)
            GlassSurface {
                Layout.fillWidth: true
                visible: detailsScroll.visibleEpisodes.length > 0
                radius: 18
                glassEnabled: detailsScroll.glassEffects
                isLight: detailsScroll.isLight
                backdropItem: detailsScroll.backdropItem
                surfaceColor: detailsScroll.surfaceColor
                borderColor: detailsScroll.borderColor
                highlightColor: detailsScroll.highlightColor
                fillOpacity: detailsScroll.isLight ? 0.76 : 0.56
                implicitHeight: episodeList.implicitHeight + 12

                ColumnLayout {
                    id: episodeList
                    objectName: "episodeList"
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 0

                    Repeater {
                        model: detailsScroll.visibleEpisodes
                        delegate: Item {
                            id: epRow
                            required property var modelData
                            required property int index
                            readonly property int globalIdx: detailsScroll.episodeGlobalIndex(epRow.index)
                            readonly property bool isSelected: detailsScroll.episodeCursor === epRow.index
                            readonly property bool isWatched: !!modelData.watched
                            readonly property bool isLast: epRow.index === detailsScroll.visibleEpisodes.length - 1
                            Layout.fillWidth: true
                            Layout.preferredHeight: 54

                            // Smooth rounded hover/selected wash (no heavy bordered boxes)
                            Rectangle {
                                anchors.fill: parent
                                radius: 12
                                color: isSelected || epMouse.containsMouse
                                    ? (detailsScroll.isLight ? Qt.rgba(0, 0, 0, 0.045) : Qt.rgba(1, 1, 1, 0.065))
                                    : "transparent"
                                Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                            }

                            // Inset macOS hairline separator
                            Rectangle {
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 56
                                anchors.rightMargin: 14
                                height: 1
                                visible: !epRow.isLast && !epRow.isSelected && !epMouse.containsMouse
                                color: Qt.rgba(detailsScroll.fgColor.r, detailsScroll.fgColor.g, detailsScroll.fgColor.b, 0.07)
                            }

                            MouseArea {
                                id: epMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    detailsScroll.episodeCursor = epRow.index
                                    if (epRow.globalIdx >= 0)
                                        backend.openEpisodeReleases(epRow.globalIdx)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 10
                                spacing: 12

                                Label {
                                    Layout.preferredWidth: 30
                                    text: String(epRow.modelData.number)
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    font.features: ({ "tnum": 1 })
                                    color: epRow.isWatched
                                        ? detailsScroll.semanticColor(detailsScroll.successColor)
                                        : detailsScroll.subtleColor
                                    horizontalAlignment: Text.AlignLeft
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Label {
                                        Layout.fillWidth: true
                                        text: epRow.modelData.title
                                        elide: Text.ElideRight
                                        color: detailsScroll.fgColor
                                        opacity: epRow.isWatched ? 0.58 : 1.0
                                        font.pixelSize: 13
                                        font.weight: epRow.isWatched ? Font.Normal : Font.Medium
                                        horizontalAlignment: Text.AlignLeft
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.maximumWidth: 200
                                        Layout.preferredHeight: 3
                                        radius: 1.5
                                        visible: (epRow.modelData.progress > 0 && !epRow.isWatched) || !!(epRow.modelData.downloading)
                                        color: Qt.rgba(detailsScroll.fgColor.r, detailsScroll.fgColor.g, detailsScroll.fgColor.b, 0.14)

                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: parent.width * Math.max(0, Math.min(1, epRow.modelData.downloading ? (epRow.modelData.downloadProgress || 0) : (epRow.modelData.progress || 0)))
                                            radius: 1.5
                                            color: detailsScroll.accentColor
                                            Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                                        }
                                    }
                                }

                                Label {
                                    visible: !!(epRow.isWatched || epRow.modelData.downloaded || epRow.modelData.downloading)
                                    text: epRow.isWatched
                                        ? qsTr("Watched")
                                        : (epRow.modelData.downloaded
                                            ? qsTr("Downloaded")
                                            : qsTr("%1%").arg(((epRow.modelData.downloadProgress || 0) * 100).toLocaleString(Qt.locale(), 'f', 0)))
                                    color: epRow.isWatched
                                        ? detailsScroll.semanticColor(detailsScroll.successColor)
                                        : detailsScroll.subtleColor
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }

                                Rectangle {
                                    Layout.preferredWidth: 28
                                    Layout.preferredHeight: 28
                                    radius: 14
                                    opacity: epRow.isWatched || epMouse.containsMouse || wMouse.containsMouse || epRow.isSelected ? 1.0 : 0.35
                                    scale: wMouse.pressed ? 0.88 : 1.0
                                    color: wMouse.containsMouse
                                        ? (detailsScroll.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.12))
                                        : "transparent"
                                    Behavior on scale { NumberAnimation { duration: 90 } }
                                    Behavior on opacity { NumberAnimation { duration: 120 } }

                                    AppIcon {
                                        anchors.centerIn: parent
                                        name: "check"
                                        width: 13
                                        height: 13
                                        color: epRow.isWatched ? detailsScroll.semanticColor(detailsScroll.successColor) : detailsScroll.subtleColor
                                    }

                                    ToolTip.visible: wMouse.containsMouse
                                    ToolTip.delay: 400
                                    ToolTip.text: epRow.isWatched ? qsTr("Unwatch") : qsTr("Mark watched")

                                    MouseArea {
                                        id: wMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.toggleEpisodeWatched(epRow.modelData.id)
                                    }
                                }

                                Button {
                                    id: epActionBtn
                                    text: epRow.modelData.downloaded ? qsTr("Play") : qsTr("Stream")
                                    focusPolicy: Qt.NoFocus
                                    leftPadding: 13
                                    rightPadding: 13
                                    topPadding: 5
                                    bottomPadding: 5
                                    scale: epActionBtn.pressed ? 0.94 : 1.0
                                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutQuint } }
                                    onClicked: {
                                        detailsScroll.episodeCursor = epRow.index
                                        if (epRow.globalIdx >= 0) {
                                            if (epRow.modelData.downloaded || epRow.modelData.downloading)
                                                backend.streamBestRelease(epRow.globalIdx)
                                            else
                                                backend.openEpisodeReleases(epRow.globalIdx)
                                        }
                                    }
                                    background: Rectangle {
                                        z: 0
                                        implicitWidth: 76
                                        implicitHeight: 30
                                        radius: 15
                                        color: epRow.modelData.downloaded
                                            ? (epActionBtn.down ? Qt.darker(detailsScroll.accentColor, 1.12) : (epActionBtn.hovered ? Qt.lighter(detailsScroll.accentColor, 1.08) : detailsScroll.accentColor))
                                            : (epActionBtn.hovered
                                                ? (detailsScroll.isLight ? Qt.rgba(0, 0, 0, 0.11) : Qt.rgba(1, 1, 1, 0.16))
                                                : (detailsScroll.isLight ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.09)))
                                        Behavior on color { ColorAnimation { duration: 120 } }
                                    }
                                    contentItem: RowLayout {
                                        z: 1
                                        spacing: 5
                                        Item { Layout.fillWidth: true }
                                        AppIcon {
                                            name: "play"
                                            filled: true
                                            Layout.preferredWidth: 10
                                            Layout.preferredHeight: 10
                                            color: epRow.modelData.downloaded ? detailsScroll.accentFgColor : detailsScroll.fgColor
                                        }
                                        Label {
                                            text: epActionBtn.text
                                            font.pixelSize: 12
                                            font.weight: Font.Medium
                                            color: epRow.modelData.downloaded ? detailsScroll.accentFgColor : detailsScroll.fgColor
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                }
                            }
                        }
                    }
                }
            }

            GlassSurface {
                Layout.fillWidth: true
                Layout.preferredHeight: 88
                visible: backend.currentEpisodes.length === 0 && !backend.detailsLoading
                radius: 18
                glassEnabled: detailsScroll.glassEffects
                isLight: detailsScroll.isLight
                backdropItem: detailsScroll.backdropItem
                surfaceColor: detailsScroll.surfaceColor
                borderColor: detailsScroll.borderColor
                highlightColor: detailsScroll.highlightColor
                fillOpacity: detailsScroll.isLight ? 0.72 : 0.54

                RowLayout {
                    anchors.centerIn: parent
                    spacing: 10

                    AppIcon {
                        name: "film"
                        Layout.preferredWidth: 18
                        Layout.preferredHeight: 18
                        color: detailsScroll.subtleColor
                    }

                    Label {
                        text: qsTr("No episodes available.")
                        color: detailsScroll.subtleColor
                        font.pixelSize: 13
                    }
                }
            }
        }
    }
}
