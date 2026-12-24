import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Item {
    id: page
    property bool activePage: true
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
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.72)
    property color highlightColor: Qt.rgba(1, 1, 1, 0.24)
    property color dangerColor: theme.colors.red !== undefined ? theme.colors.red : "#d35f5f"
    property color successColor: theme.colors.green !== undefined ? theme.colors.green : "#4ea854"
    property int effRadius: theme.radius
    property Item backdropItem: null

    signal openAnime(int anilistId)
    signal openAnimeFrom(int anilistId, Item sourceItem)

    readonly property alias searchBarItem: spotlightPill
    property bool morphHideSearchBar: false
    property real morphBarOpacity: 1.0
    property real morphBodyOpacity: 1.0
    property real morphBodyOffsetY: 0.0

    readonly property bool typing: queryField.activeFocus
    readonly property int pad: width >= 760 ? 32 : 18

    function semanticColor(c) {
        return page.isLight ? Qt.darker(c, 1.30) : c
    }

    function filterLabel(id) {
        switch (id) {
        case "Romance": return qsTr("Romance")
        case "Isekai": return qsTr("Isekai")
        case "Fantasy": return qsTr("Fantasy")
        case "Newly Released": return qsTr("Newly Released")
        case "Action": return qsTr("Action")
        case "Sci-Fi": return qsTr("Sci-Fi")
        case "Drama": return qsTr("Drama")
        case "Mystery": return qsTr("Mystery")
        default: return id
        }
    }

    readonly property bool hasActiveInput: backend.query.trim().length > 0 || backend.activeFilter !== ""

    function focusInput() {
        queryField.forceActiveFocus()
    }

    function dropFocus() {
        queryField.focus = false
    }

    function moveSelection(delta) {
        if (searchList.count <= 0)
            return
        let next = searchList.currentIndex < 0 ? 0 : searchList.currentIndex + delta
        next = Math.max(0, Math.min(searchList.count - 1, next))
        searchList.currentIndex = next
        searchList.positionViewAtIndex(next, GridView.Contain)
    }

    function activateSelection() {
        if (searchList.currentIndex >= 0 && searchList.currentIndex < backend.searchResults.length)
            page.openAnime(backend.searchResults[searchList.currentIndex].anilistId)
    }

    onActivePageChanged: {
        if (!activePage)
            searchDebounce.stop()
    }

    Timer {
        id: searchDebounce
        interval: 350
        onTriggered: {
            const q = queryField.text.trim()
            if (q.length >= 2)
                backend.search()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: page.pad
        anchors.rightMargin: page.pad
        anchors.bottomMargin: page.pad
        anchors.topMargin: page.topInset > 0 ? (page.topInset + 22) : page.pad
        spacing: 22

        // Unified Apple Spotlight Liquid Glass search capsule (no detached boxy Search button)
        GlassSurface {
            id: spotlightPill
            Layout.fillWidth: true
            Layout.maximumWidth: 640
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: 50
            radius: 25
            opacity: page.morphHideSearchBar ? page.morphBarOpacity : 1.0
            glassEnabled: page.glassEffects
            isLight: page.isLight
            backdropItem: page.backdropItem
            elevated: true
            scale: queryField.activeFocus ? 1.012 : 1.0
            transformOrigin: Item.Center
            Behavior on scale { NumberAnimation { duration: 220; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0] } }
            surfaceColor: page.surfaceColor
            borderColor: queryField.activeFocus
                ? (page.isLight ? Qt.rgba(page.accentColor.r, page.accentColor.g, page.accentColor.b, 0.52) : Qt.rgba(1, 1, 1, 0.34))
                : page.borderColor
            border.width: queryField.activeFocus ? 1.5 : 1
            highlightColor: page.highlightColor
            fillOpacity: page.isLight ? 0.78 : 0.58

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 8
                spacing: 10

                AppIcon {
                    name: "search"
                    Layout.preferredWidth: 17
                    Layout.preferredHeight: 17
                    color: queryField.activeFocus ? page.fgColor : page.subtleColor
                    Behavior on color { ColorAnimation { duration: 160; easing.type: Easing.OutCubic } }
                }

                Basic.TextField {
                    id: queryField
                    objectName: "queryField"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    placeholderText: qsTr("Search by English or Japanese title…")
                    color: page.fgColor
                    placeholderTextColor: page.subtleColor
                    selectionColor: Qt.rgba(page.accentColor.r, page.accentColor.g, page.accentColor.b, 0.30)
                    selectedTextColor: page.fgColor
                    font.pixelSize: 15
                    leftPadding: 0
                    rightPadding: 0
                    topPadding: 0
                    bottomPadding: 0
                    verticalAlignment: TextInput.AlignVCenter
                    background: Item {}
                    text: backend.query
                    onTextChanged: {
                        if (backend.query !== text)
                            backend.query = text
                        if (text.trim().length >= 2 && queryField.activeFocus)
                            searchDebounce.restart()
                        else
                            searchDebounce.stop()
                    }
                    onAccepted: {
                        searchDebounce.stop()
                        backend.search()
                        queryField.focus = false
                    }
                }

                BusyIndicator {
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    padding: 0
                    running: page.activePage && backend.loading
                    visible: running
                }

                // Inline clear circle
                Rectangle {
                    id: clearButton
                    objectName: "clearButton"
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 24
                    radius: 12
                    visible: backend.query.length > 0
                    scale: clearMouse.pressed ? 0.88 : 1.0
                    color: clearMouse.containsMouse
                        ? (page.isLight ? Qt.rgba(0, 0, 0, 0.14) : Qt.rgba(1, 1, 1, 0.18))
                        : (page.isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.10))
                    Behavior on scale { NumberAnimation { duration: 90 } }
                    Behavior on color { ColorAnimation { duration: 120 } }

                    AppIcon {
                        anchors.centerIn: parent
                        name: "close"
                        width: 11
                        height: 11
                        color: page.subtleColor
                    }

                    ToolTip.visible: clearMouse.containsMouse
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Clear")

                    MouseArea {
                        id: clearMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            searchDebounce.stop()
                            queryField.text = ""
                            backend.query = ""
                            queryField.forceActiveFocus()
                        }
                    }
                }

                // Inline circular submit arrow inside the Spotlight pill (keeps objectName: searchButton)
                Button {
                    id: searchButton
                    objectName: "searchButton"
                    text: qsTr("Search")
                    focusPolicy: Qt.NoFocus
                    enabled: backend.query.trim().length > 0 && !backend.loading
                    visible: backend.query.trim().length > 0
                    padding: 0
                    implicitWidth: 32
                    implicitHeight: 32
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    Layout.minimumWidth: 32
                    Layout.maximumWidth: 32
                    Layout.minimumHeight: 32
                    Layout.maximumHeight: 32
                    scale: searchButton.pressed ? 0.90 : 1.0
                    opacity: enabled ? 1.0 : 0.45
                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutQuint } }
                    Behavior on opacity { NumberAnimation { duration: 140 } }
                    onClicked: {
                        searchDebounce.stop()
                        backend.search()
                        queryField.focus = false
                    }
                    background: Rectangle {
                        z: 0
                        radius: 16
                        color: searchButton.down
                            ? Qt.darker(page.accentColor, 1.12)
                            : (searchButton.hovered ? Qt.lighter(page.accentColor, 1.08) : page.accentColor)
                        Behavior on color { ColorAnimation { duration: 130 } }
                    }
                    contentItem: Item {
                        z: 1
                        AppIcon {
                            anchors.centerIn: parent
                            name: "chevronRight"
                            width: 15
                            height: 15
                            color: page.accentFgColor
                        }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }

        // Delicate rounded glass suggestion chips
        ColumnLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: 640
            Layout.alignment: Qt.AlignHCenter
            visible: backend.recentSearches.length > 0 && backend.searchResults.length === 0 && !backend.loading && backend.activeFilter === ""
            opacity: page.morphBodyOpacity
            transform: Translate { y: page.morphBodyOffsetY }
            spacing: 10

            RowLayout {
                Layout.fillWidth: true

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Recent searches")
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: page.subtleColor
                    horizontalAlignment: Text.AlignLeft
                }

                Button {
                    id: clearHistBtn
                    text: qsTr("Clear history")
                    focusPolicy: Qt.NoFocus
                    leftPadding: 10
                    rightPadding: 10
                    topPadding: 3
                    bottomPadding: 3
                    onClicked: backend.clearSearchHistory()
                    background: Rectangle {
                        z: 0
                        implicitWidth: 86
                        implicitHeight: 24
                        radius: 12
                        color: clearHistBtn.hovered ? page.hoverColor : "transparent"
                        Behavior on color { ColorAnimation { duration: 120 } }
                    }
                    contentItem: Label {
                        z: 1
                        text: clearHistBtn.text
                        font.pixelSize: 12
                        color: page.subtleColor
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: backend.recentSearches
                    delegate: GlassSurface {
                        id: chip
                        required property string modelData
                        height: 30
                        width: chipRow.implicitWidth + 24
                        radius: 15
                        glassEnabled: page ? page.glassEffects : false
                        isLight: page ? page.isLight : false
                        backdropItem: page ? page.backdropItem : null
                        surfaceColor: page ? (chipMouse.containsMouse ? page.hoverColor : page.surfaceColor) : "transparent"
                        borderColor: page
                            ? (chipMouse.containsMouse
                                ? (page.isLight ? Qt.rgba(0, 0, 0, 0.16) : Qt.rgba(1, 1, 1, 0.24))
                                : page.borderColor)
                            : "transparent"
                        highlightColor: page ? page.highlightColor : "transparent"
                        fillOpacity: page ? (page.isLight ? 0.72 : 0.54) : 0.0
                        scale: chipMouse.pressed ? 0.96 : 1.0
                        transform: Translate {
                            y: chipMouse.containsMouse && !chipMouse.pressed ? -1 : 0
                            Behavior on y { NumberAnimation { duration: 140; easing.type: Easing.OutQuint } }
                        }
                        Behavior on scale { NumberAnimation { duration: 90 } }

                        RowLayout {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 6

                            AppIcon {
                                name: "clock"
                                Layout.preferredWidth: 12
                                Layout.preferredHeight: 12
                                color: page ? page.subtleColor : "transparent"
                            }

                            Label {
                                text: chip.modelData
                                color: page ? page.fgColor : "transparent"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }
                        }

                        MouseArea {
                            id: chipMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                searchDebounce.stop()
                                queryField.focus = false
                                backend.runSearchQuery(chip.modelData)
                            }
                        }
                    }
                }
            }
        }

        // Calm Results header (also shows active genre/tag/newly-released filter chip)
        RowLayout {
            Layout.fillWidth: true
            visible: backend.searchResults.length > 0 || backend.activeFilter !== ""
            opacity: page.morphBodyOpacity
            transform: Translate { y: page.morphBodyOffsetY }
            spacing: 10

            Label {
                text: backend.activeFilter !== "" ? page.filterLabel(backend.activeFilter) : qsTr("Results")
                font.weight: Font.DemiBold
                font.pixelSize: 20
                font.letterSpacing: -0.4
                color: page.fgColor
                horizontalAlignment: Text.AlignLeft
            }

            Label {
                visible: backend.searchResults.length > 0
                text: String(backend.searchResults.length)
                font.pixelSize: 14
                font.weight: Font.Medium
                color: page.subtleColor
                opacity: 0.72
            }

            GlassSurface {
                visible: backend.activeFilter !== ""
                Layout.preferredHeight: 26
                Layout.preferredWidth: filterChipRow.implicitWidth + 18
                radius: 13
                glassEnabled: page.glassEffects
                isLight: page.isLight
                backdropItem: page.backdropItem
                surfaceColor: filterClearMouse.containsMouse ? page.hoverColor : page.surfaceColor
                borderColor: page.borderColor
                highlightColor: page.highlightColor
                fillOpacity: page.isLight ? 0.74 : 0.56
                scale: filterClearMouse.pressed ? 0.94 : 1.0
                Behavior on scale { NumberAnimation { duration: 90 } }

                RowLayout {
                    id: filterChipRow
                    anchors.centerIn: parent
                    spacing: 5

                    Label {
                        text: qsTr("Clear")
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        color: page.subtleColor
                    }

                    AppIcon {
                        name: "close"
                        Layout.preferredWidth: 10
                        Layout.preferredHeight: 10
                        color: page.subtleColor
                    }
                }

                MouseArea {
                    id: filterClearMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.clearBrowseFilter()
                }
            }

            Item { Layout.fillWidth: true }
        }

        // Responsive art-first poster grid
        GridView {
            id: searchList
            objectName: "searchList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            visible: backend.searchResults.length > 0
            opacity: page.morphBodyOpacity
            transform: Translate { y: page.morphBodyOffsetY }
            cellWidth: Math.max(170, width / Math.max(2, Math.floor(width / 188)))
            cellHeight: 316
            flickDeceleration: 2400
            maximumFlickVelocity: 3200
            cacheBuffer: 180
            model: backend.searchResults
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                required property var modelData
                required property int index
                width: searchList.cellWidth
                height: searchList.cellHeight

                AnimePosterCard {
                    id: sPosterCard
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    anchors.topMargin: 6
                    anchors.bottomMargin: 14
                    animeData: modelData
                    selected: searchList.currentIndex === index
                    glassEffects: page.glassEffects
                    isLight: page.isLight
                    backdropItem: page.backdropItem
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
                        searchList.currentIndex = index
                        page.openAnimeFrom(modelData.anilistId, sPosterCard.posterItem)
                        page.openAnime(modelData.anilistId)
                    }
                }
            }
        }

        // Sleek discovery empty state with curated genre quick-cards
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: backend.searchResults.length === 0 && !backend.loading
            opacity: page.morphBodyOpacity
            transform: Translate { y: page.morphBodyOffsetY }

            ColumnLayout {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: page.hasActiveInput ? Math.max(40, (parent.height - height) * 0.4) : 10
                spacing: 14
                width: Math.min(parent.width, 640)

                // Curated genre launcher tiles when idle (zero barren void!)
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !page.hasActiveInput
                    spacing: 10

                    Label {
                        text: qsTr("Genres")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: page.subtleColor
                        horizontalAlignment: Text.AlignLeft
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: page.width >= 560 ? 3 : 2
                        rowSpacing: 10
                        columnSpacing: 10

                        Repeater {
                            model: [
                                { label: qsTr("Action"), query: "Action", icon: "play" },
                                { label: qsTr("Fantasy"), query: "Fantasy", icon: "star" },
                                { label: qsTr("Sci-Fi"), query: "Sci-Fi", icon: "film" },
                                { label: qsTr("Drama"), query: "Drama", icon: "bookmark" },
                                { label: qsTr("Romance"), query: "Romance", icon: "star" },
                                { label: qsTr("Mystery"), query: "Mystery", icon: "search" }
                            ]
                            delegate: GlassSurface {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredHeight: 68
                                radius: 16
                                glassEnabled: page.glassEffects
                                isLight: page.isLight
                                backdropItem: page.backdropItem
                                interactive: true
                                surfaceColor: gCardMouse.containsMouse ? page.hoverColor : page.surfaceColor
                                borderColor: gCardMouse.containsMouse
                                    ? (page.isLight ? Qt.rgba(0, 0, 0, 0.16) : Qt.rgba(1, 1, 1, 0.24))
                                    : page.borderColor
                                highlightColor: page.highlightColor
                                fillOpacity: page.isLight ? 0.78 : 0.62
                                scale: gCardMouse.pressed ? 0.96 : (gCardMouse.containsMouse ? 1.015 : 1.0)
                                Behavior on scale { SpringAnimation { spring: 4.8; damping: 0.38; mass: 0.7 } }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 14
                                    spacing: 12

                                    Rectangle {
                                        Layout.preferredWidth: 34
                                        Layout.preferredHeight: 34
                                        radius: 10
                                        color: page.isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.08)

                                        AppIcon {
                                            anchors.centerIn: parent
                                            name: modelData.icon
                                            width: 15
                                            height: 15
                                            color: page.fgColor
                                            opacity: 0.85
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData.label
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        color: page.fgColor
                                        elide: Text.ElideRight
                                    }

                                    AppIcon {
                                        name: "chevronRight"
                                        Layout.preferredWidth: 13
                                        Layout.preferredHeight: 13
                                        color: page.subtleColor
                                        opacity: gCardMouse.containsMouse ? 0.9 : 0.45
                                    }
                                }

                                MouseArea {
                                    id: gCardMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        searchDebounce.stop()
                                        queryField.focus = false
                                        backend.browseGenre(modelData.query)
                                    }
                                }
                            }
                        }
                    }
                }

                // Error / empty search feedback when user typed a query or picked a filter
                ColumnLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: page.hasActiveInput ? 0 : 28
                    spacing: 10
                    width: Math.min(parent.width, 400)

                    AppIcon {
                        visible: page.hasActiveInput
                        Layout.alignment: Qt.AlignHCenter
                        name: "search"
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        strokeWidth: 1.5
                        color: page.subtleColor
                        opacity: 0.45
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        visible: page.hasActiveInput
                        text: qsTr("No results found.")
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                        font.letterSpacing: -0.2
                        color: page.fgColor
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: page.hasActiveInput && backend.error !== ""
                        text: backend.error
                        font.pixelSize: 12
                        color: page.semanticColor(page.dangerColor)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: page.hasActiveInput && backend.error === ""
                        text: qsTr("Try checking the spelling or switching between Romaji and English titles.")
                        font.pixelSize: 13
                        color: page.subtleColor
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !page.hasActiveInput
                        text: qsTr("Search for an anime to get started.")
                        font.pixelSize: 13
                        color: page.subtleColor
                        opacity: 0.72
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Button {
                        id: retrySearchBtn
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 6
                        visible: page.hasActiveInput && backend.error !== ""
                        text: qsTr("Retry")
                        focusPolicy: Qt.NoFocus
                        leftPadding: 18
                        rightPadding: 18
                        topPadding: 8
                        bottomPadding: 8
                        scale: retrySearchBtn.pressed ? 0.95 : 1.0
                        Behavior on scale { NumberAnimation { duration: 90 } }
                        onClicked: {
                            if (backend.activeFilter !== "")
                                backend.browseGenre(backend.activeFilter)
                            else
                                backend.search()
                        }
                        background: Rectangle {
                            z: 0
                            implicitWidth: 80
                            implicitHeight: 36
                            radius: 18
                            color: retrySearchBtn.down
                                ? Qt.darker(page.accentColor, 1.12)
                                : (retrySearchBtn.hovered ? Qt.lighter(page.accentColor, 1.08) : page.accentColor)
                            Behavior on color { ColorAnimation { duration: 120 } }
                        }
                        contentItem: Label {
                            z: 1
                            text: retrySearchBtn.text
                            font.weight: Font.DemiBold
                            color: page.accentFgColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
            }
        }
    }
}
