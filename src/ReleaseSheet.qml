import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Popup {
    id: sheet
    property string episodeTitle: ""
    property string animeTitle: ""
    property var releases: []
    property var subQualities: []
    property var dubQualities: []
    property bool loading: false
    property string errorText: ""
    property bool torrentAvailable: true
    property string torrentUnavailableReason: ""
    property bool rightToLeft: false
    property bool manualSearchSupported: true

    property bool glassEffects: true
    property bool isLight: theme.light
    property color bgColor: theme.background
    property color surfaceColor: theme.background
    property color chromeColor: theme.background
    property color hoverColor: theme.colors.selection
    property color accentColor: theme.accent
    property color accentFgColor: theme.accentForeground
    property color fgColor: theme.foreground
    property color borderColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.14)
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.60)
    property color highlightColor: Qt.rgba(1, 1, 1, 0.24)
    property color dangerColor: theme.colors.red !== undefined ? theme.colors.red : "#ff453a"
    property color successColor: theme.colors.green !== undefined ? theme.colors.green : "#30d158"
    property int effRadius: theme.radius
    property Item backdropItem: null

    property bool showAllReleases: false
    property bool showManualSearch: false

    signal retryRequested()
    signal manualSearchRequested(string query)
    signal copyMagnetRequested(string magnetLink)
    signal downloadRequested(var release)
    signal streamRequested(var release)
    signal openMagnetRequested(string magnetLink)

    readonly property bool manualFieldVisible: sheet.manualSearchSupported && (sheet.showManualSearch || (!sheet.loading && (sheet.errorText !== "" || sheet.releases.length === 0)))
    readonly property bool manualTyping: sheet.manualFieldVisible && manualQueryField.activeFocus
    readonly property color hairlineColor: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.08 : 0.09)
    readonly property color controlFill: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.05 : 0.07)
    readonly property color controlHover: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.09 : 0.12)

    function semanticColor(c) {
        return sheet.isLight ? Qt.darker(c, 1.18) : c
    }

    function audioBadgeLabel(item) {
        if (!item)
            return ""
        if (item.dualAudio || item.audioLabel === "Dual Audio")
            return qsTr("Dual Audio")
        if (item.audioLabel === "Dub" || (item.hasDub && !item.hasSub))
            return qsTr("Dub")
        return qsTr("Sub")
    }

    modal: true
    focus: true
    padding: 0
    transformOrigin: Item.Center
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation {
                property: "scale"
                from: 0.94
                to: 1.0
                duration: 300
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0]
            }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.InCubic }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.96; duration: 150; easing.type: Easing.InCubic }
        }
    }

    onOpened: {
        sheet.showAllReleases = false
        sheet.showManualSearch = false
        manualQueryField.text = ""
        sheetFlick.contentY = 0
    }

    // Reusable capsule button (preserves hover, press, enabled, and optional hairline border)
    component ActionPill: Rectangle {
        id: pill
        property string text: ""
        property bool primary: false
        property bool borderless: false
        property bool activeBtn: true
        property color textColor: primary ? sheet.accentFgColor : sheet.fgColor
        property int fontSize: 12
        property int hPad: 24
        property int pillHeight: 30
        property int fontWeight: primary ? Font.DemiBold : Font.Medium
        signal clicked()

        Layout.preferredWidth: pillLbl.implicitWidth + hPad
        Layout.preferredHeight: pillHeight
        radius: pillHeight / 2
        opacity: activeBtn ? 1.0 : 0.45
        color: primary
            ? (activeBtn
                ? (pillMouse.pressed ? Qt.darker(sheet.accentColor, 1.12) : (pillMouse.containsMouse ? Qt.lighter(sheet.accentColor, 1.08) : sheet.accentColor))
                : sheet.controlFill)
            : (pillMouse.containsMouse ? sheet.controlHover : (borderless ? "transparent" : sheet.controlFill))
        border.width: (!primary && !borderless) ? 1 : 0
        border.color: sheet.hairlineColor
        scale: pillMouse.pressed && activeBtn ? 0.95 : 1.0
        Behavior on scale { NumberAnimation { duration: 80 } }

        Label {
            id: pillLbl
            anchors.centerIn: parent
            text: pill.text
            font.pixelSize: pill.fontSize
            font.weight: pill.fontWeight
            color: (pill.primary && !pill.activeBtn) ? sheet.subtleColor : pill.textColor
        }

        MouseArea {
            id: pillMouse
            anchors.fill: parent
            enabled: pill.activeBtn
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: pill.clicked()
        }
    }

    // Reusable grouped Sub / Dub quality section (removes ~340 lines of duplicate QML)
    component QualitySection: ColumnLayout {
        id: qSec
        property string heading: ""
        property string subtitle: ""
        property var items: []
        property string emptyText: ""
        property bool showRecommendedBadge: false
        property int fadeDuration: 180

        Layout.fillWidth: true
        spacing: 8
        visible: !sheet.loading && sheet.releases.length > 0
        onVisibleChanged: {
            if (visible && sheet.opened) {
                qSec.opacity = 0.08
                qFade.restart()
            } else {
                qFade.stop()
            }
        }
        NumberAnimation { id: qFade; target: qSec; property: "opacity"; to: 1.0; duration: qSec.fadeDuration; easing.type: Easing.OutCubic }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            spacing: 8

            Label {
                text: qSec.heading
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: sheet.fgColor
            }

            Label {
                Layout.fillWidth: true
                text: qSec.subtitle
                font.pixelSize: 12
                color: sheet.subtleColor
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignLeft
            }
        }

        Rectangle {
            Layout.fillWidth: true
            radius: 16
            color: sheet.isLight ? Qt.rgba(0, 0, 0, 0.025) : Qt.rgba(1, 1, 1, 0.04)
            border.width: 1
            border.color: sheet.hairlineColor
            implicitHeight: qListCol.implicitHeight + (qSec.items.length === 0 ? 28 : 8)

            ColumnLayout {
                id: qListCol
                anchors.fill: parent
                anchors.topMargin: qSec.items.length === 0 ? 14 : 4
                anchors.bottomMargin: qSec.items.length === 0 ? 14 : 4
                spacing: 0

                Repeater {
                    model: qSec.items
                    delegate: Item {
                        id: qRow
                        required property int index
                        required property var modelData
                        readonly property bool isRec: !!(modelData && modelData.recommended)
                        Layout.fillWidth: true
                        implicitHeight: qInner.implicitHeight + 18

                        Rectangle {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            anchors.topMargin: 2
                            anchors.bottomMargin: 2
                            radius: 10
                            color: qHover.hovered
                                ? Qt.rgba(sheet.fgColor.r, sheet.fgColor.g, sheet.fgColor.b, sheet.isLight ? 0.04 : 0.06)
                                : "transparent"
                        }

                        HoverHandler { id: qHover }

                        RowLayout {
                            id: qInner
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 14
                            anchors.topMargin: 9
                            anchors.bottomMargin: 9
                            spacing: 14

                            Label {
                                Layout.preferredWidth: 58
                                text: qRow.modelData.qualityLabel || qRow.modelData.resolution || qsTr("Other")
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                color: qRow.isRec ? sheet.semanticColor(sheet.accentColor) : sheet.fgColor
                                horizontalAlignment: Text.AlignLeft
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                RowLayout {
                                    spacing: 8

                                    Label {
                                        text: qRow.modelData.sizeText || qsTr("Unknown size")
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                        color: sheet.fgColor
                                    }

                                    Rectangle {
                                        visible: qSec.showRecommendedBadge && qRow.isRec
                                        radius: 6
                                        color: Qt.rgba(sheet.accentColor.r, sheet.accentColor.g, sheet.accentColor.b, 0.14)
                                        Layout.preferredWidth: recLbl.implicitWidth + 12
                                        Layout.preferredHeight: 18

                                        Label {
                                            id: recLbl
                                            anchors.centerIn: parent
                                            text: qsTr("Recommended")
                                            font.pixelSize: 10
                                            font.weight: Font.DemiBold
                                            color: sheet.semanticColor(sheet.accentColor)
                                        }
                                    }

                                    Rectangle {
                                        visible: !!(qRow.modelData.dualAudio)
                                        radius: 6
                                        color: sheet.controlFill
                                        Layout.preferredWidth: dualLbl.implicitWidth + 12
                                        Layout.preferredHeight: 18

                                        Label {
                                            id: dualLbl
                                            anchors.centerIn: parent
                                            text: qsTr("Dual Audio")
                                            font.pixelSize: 10
                                            font.weight: Font.Medium
                                            color: sheet.subtleColor
                                        }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: {
                                        let parts = [qsTr("%1 seeders").arg(qRow.modelData.seeders || 0)]
                                        if (qRow.modelData.group)
                                            parts.push(qRow.modelData.group)
                                        if ((qRow.modelData.altCount || 0) > 1)
                                            parts.push(qsTr("%1 options").arg(qRow.modelData.altCount))
                                        return parts.join(" · ")
                                    }
                                    font.pixelSize: 11
                                    color: sheet.subtleColor
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignLeft
                                }
                            }

                            ActionPill {
                                visible: sheet.torrentAvailable
                                text: qsTr("Download")
                                onClicked: sheet.downloadRequested(qRow.modelData)
                            }

                            Rectangle {
                                Layout.preferredWidth: stLbl.implicitWidth + 30
                                Layout.preferredHeight: 30
                                radius: 15
                                color: stMouse.pressed
                                    ? Qt.darker(sheet.accentColor, 1.12)
                                    : (stMouse.containsMouse ? Qt.lighter(sheet.accentColor, 1.08) : sheet.accentColor)
                                scale: stMouse.pressed ? 0.95 : 1.0
                                Behavior on scale { NumberAnimation { duration: 80 } }

                                RowLayout {
                                    anchors.centerIn: parent
                                    spacing: 5
                                    AppIcon {
                                        name: sheet.torrentAvailable ? "play" : "external"
                                        filled: sheet.torrentAvailable
                                        Layout.preferredWidth: 10
                                        Layout.preferredHeight: 10
                                        color: sheet.accentFgColor
                                    }
                                    Label {
                                        id: stLbl
                                        text: sheet.torrentAvailable ? qsTr("Stream") : qsTr("Open magnet")
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        color: sheet.accentFgColor
                                    }
                                }

                                MouseArea {
                                    id: stMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        if (sheet.torrentAvailable)
                                            sheet.streamRequested(qRow.modelData)
                                        else
                                            sheet.openMagnetRequested(qRow.modelData.magnetLink)
                                    }
                                }
                            }
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 88
                            anchors.rightMargin: 16
                            height: 1
                            visible: qRow.index < qSec.items.length - 1
                            color: sheet.hairlineColor
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    visible: qSec.items.length === 0
                    text: qSec.emptyText
                    font.pixelSize: 12
                    color: sheet.subtleColor
                    horizontalAlignment: Text.AlignLeft
                }
            }
        }
    }

    onClosed: {
        rawFadeAnim.stop()
    }

    background: GlassSurface {
        radius: 24
        glassEnabled: sheet.glassEffects
        isLight: sheet.isLight
        surfaceColor: sheet.surfaceColor
        borderColor: Qt.rgba(sheet.fgColor.r, sheet.fgColor.g, sheet.fgColor.b, sheet.isLight ? 0.14 : 0.16)
        highlightColor: sheet.highlightColor
        backdropItem: sheet.backdropItem
        elevated: true
        fillOpacity: sheet.glassEffects ? (sheet.backdropItem ? (sheet.isLight ? 0.78 : 0.72) : (sheet.isLight ? 0.92 : 0.86)) : 1.0
        sheenStrength: 1.0
        topRimOpacity: sheet.isLight ? 0.92 : 0.34
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, sheet.isLight ? 0.28 : 0.52)
        opacity: sheet.opened ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
    }

    ColumnLayout {
        id: sheetShell
        anchors.fill: parent
        spacing: 0
        LayoutMirroring.enabled: sheet.rightToLeft
        LayoutMirroring.childrenInherit: true

        transform: Translate {
            y: sheet.opened ? 0 : 14
            Behavior on y { NumberAnimation { duration: 240; easing.type: Easing.OutQuint } }
        }

        // Clean macOS sheet header
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 74

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: sheet.hairlineColor
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 20
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        text: sheet.episodeTitle !== ""
                            ? qsTr("Stream %1").arg(sheet.episodeTitle)
                            : qsTr("Select quality")
                        font.pixelSize: 19
                        font.bold: true
                        font.letterSpacing: -0.3
                        color: sheet.fgColor
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: sheet.animeTitle.length > 0 || (!sheet.loading && sheet.releases.length > 0)
                        text: {
                            let parts = []
                            if (sheet.animeTitle.length > 0)
                                parts.push(sheet.animeTitle)
                            if (!sheet.loading && sheet.releases.length > 0)
                                parts.push(qsTr("%n release(s) found", "", sheet.releases.length))
                            return parts.join(" · ")
                        }
                        font.pixelSize: 12
                        color: sheet.subtleColor
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                    }
                }

                Rectangle {
                    objectName: "releaseSheetClose"
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    radius: 16
                    color: closeMouse.containsMouse ? sheet.controlHover : sheet.controlFill
                    border.width: 1
                    border.color: sheet.hairlineColor
                    scale: closeMouse.pressed ? 0.90 : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    AppIcon {
                        anchors.centerIn: parent
                        name: "close"
                        width: 13
                        height: 13
                        strokeWidth: 2.0
                        color: sheet.fgColor
                    }

                    MouseArea {
                        id: closeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: sheet.close()
                    }
                }
            }
        }

        // Scrollable body
        Flickable {
            id: sheetFlick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: bodyCol.implicitHeight + 44
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: bodyCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 24
                anchors.rightMargin: 24
                anchors.topMargin: 20
                spacing: 18

                // Torrent unavailable notice
                Rectangle {
                    Layout.fillWidth: true
                    visible: !sheet.torrentAvailable
                    radius: 12
                    color: sheet.controlFill
                    border.width: 1
                    border.color: sheet.hairlineColor
                    implicitHeight: unavailableRow.implicitHeight + 18

                    RowLayout {
                        id: unavailableRow
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        AppIcon {
                            name: "info"
                            Layout.preferredWidth: 15
                            Layout.preferredHeight: 15
                            color: sheet.subtleColor
                        }

                        Label {
                            Layout.fillWidth: true
                            text: sheet.torrentUnavailableReason
                            font.pixelSize: 12
                            color: sheet.subtleColor
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignLeft
                        }
                    }
                }

                // Error banner with Retry
                Rectangle {
                    Layout.fillWidth: true
                    visible: !sheet.loading && sheet.errorText !== ""
                    radius: 12
                    color: Qt.rgba(sheet.dangerColor.r, sheet.dangerColor.g, sheet.dangerColor.b, 0.10)
                    border.width: 1
                    border.color: Qt.rgba(sheet.dangerColor.r, sheet.dangerColor.g, sheet.dangerColor.b, 0.28)
                    implicitHeight: errRow.implicitHeight + 20

                    RowLayout {
                        id: errRow
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12

                        AppIcon {
                            name: "alert"
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                            color: sheet.semanticColor(sheet.dangerColor)
                        }

                        Label {
                            Layout.fillWidth: true
                            text: sheet.errorText
                            color: sheet.fgColor
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignLeft
                        }

                        ActionPill {
                            primary: true
                            text: qsTr("Retry")
                            onClicked: sheet.retryRequested()
                        }
                    }
                }

                // Clean macOS rounded manual Nyaa search bar
                RowLayout {
                    Layout.fillWidth: true
                    visible: sheet.manualFieldVisible
                    spacing: 8

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        radius: 12
                        color: sheet.controlFill
                        border.width: 1
                        border.color: manualQueryField.activeFocus
                            ? Qt.rgba(sheet.accentColor.r, sheet.accentColor.g, sheet.accentColor.b, 0.60)
                            : sheet.hairlineColor

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 11
                            anchors.rightMargin: 10
                            spacing: 8

                            AppIcon {
                                name: "search"
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                                color: sheet.subtleColor
                            }

                            Basic.TextField {
                                id: manualQueryField
                                objectName: "manualReleaseQuery"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                verticalAlignment: TextInput.AlignVCenter
                                leftPadding: 0
                                rightPadding: 0
                                topPadding: 0
                                bottomPadding: 0
                                color: sheet.fgColor
                                placeholderTextColor: sheet.subtleColor
                                selectionColor: sheet.accentColor
                                selectedTextColor: sheet.accentFgColor
                                placeholderText: qsTr("Custom Nyaa.si query (e.g. show name 09 1080p)…")
                                font.pixelSize: 13
                                background: null
                                onAccepted: {
                                    const q = text.trim()
                                    if (q.length > 0) {
                                        manualQueryField.focus = false
                                        sheet.manualSearchRequested(q)
                                    }
                                }
                            }
                        }
                    }

                    ActionPill {
                        primary: true
                        pillHeight: 36
                        hPad: 26
                        activeBtn: manualQueryField.text.trim().length > 0 && !sheet.loading
                        text: qsTr("Search Nyaa")
                        onClicked: {
                            const q = manualQueryField.text.trim()
                            if (q.length > 0) {
                                manualQueryField.focus = false
                                sheet.manualSearchRequested(q)
                            }
                        }
                    }

                    ActionPill {
                        pillHeight: 36
                        hPad: 24
                        activeBtn: !sheet.loading
                        text: qsTr("Auto")
                        onClicked: {
                            manualQueryField.text = ""
                            manualQueryField.focus = false
                            sheet.retryRequested()
                        }
                    }
                }

                // Loading state
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 260
                    visible: sheet.loading

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12

                        BusyIndicator {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            padding: 0
                            running: sheet.opened && sheet.loading
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Finding releases on Nyaa.si…")
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: sheet.fgColor
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Grouping Sub and Dub qualities by size and seeders")
                            font.pixelSize: 12
                            color: sheet.subtleColor
                        }
                    }
                }

                // ---- Sub & Dub Qualities Sections (shared component) ----
                QualitySection {
                    id: subSection
                    objectName: "subSection"
                    heading: qsTr("Sub")
                    subtitle: qsTr("Japanese audio with subtitles")
                    items: sheet.subQualities
                    emptyText: qsTr("No sub releases found for this episode.")
                    showRecommendedBadge: true
                    fadeDuration: 180
                }

                QualitySection {
                    id: dubSection
                    objectName: "dubSection"
                    heading: qsTr("Dub")
                    subtitle: qsTr("English audio and dual-audio releases")
                    items: sheet.dubQualities
                    emptyText: qsTr("No dub releases found for this episode.")
                    showRecommendedBadge: false
                    fadeDuration: 220
                }

                // Utility row: toggle raw releases & manual search capsule buttons
                RowLayout {
                    Layout.fillWidth: true
                    visible: !sheet.loading && (sheet.releases.length > 0 || sheet.manualSearchSupported)
                    spacing: 10

                    Button {
                        id: allRelToggleBtn
                        objectName: "allReleasesToggle"
                        visible: sheet.releases.length > 0
                        text: sheet.showAllReleases
                            ? qsTr("Hide all releases")
                            : qsTr("All releases (%1)").arg(sheet.releases.length)
                        focusPolicy: Qt.NoFocus
                        leftPadding: 14
                        rightPadding: 14
                        topPadding: 7
                        bottomPadding: 7
                        scale: allRelToggleBtn.pressed ? 0.96 : 1.0
                        Behavior on scale { NumberAnimation { duration: 80 } }
                        onClicked: sheet.showAllReleases = !sheet.showAllReleases
                        background: Rectangle {
                            z: 0
                            implicitHeight: 30
                            radius: 15
                            color: sheet.showAllReleases
                                ? Qt.rgba(sheet.fgColor.r, sheet.fgColor.g, sheet.fgColor.b, sheet.isLight ? 0.10 : 0.14)
                                : (allRelToggleBtn.hovered ? sheet.controlHover : sheet.controlFill)
                            border.color: sheet.hairlineColor
                            border.width: 1
                        }
                        contentItem: Label {
                            z: 1
                            text: allRelToggleBtn.text
                            font.pixelSize: 12
                            font.weight: sheet.showAllReleases ? Font.DemiBold : Font.Medium
                            color: sheet.fgColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }

                    Button {
                        id: manualToggleBtn
                        objectName: "manualSearchToggle"
                        visible: sheet.manualSearchSupported && sheet.errorText === "" && sheet.releases.length > 0
                        text: sheet.showManualSearch ? qsTr("Hide search") : qsTr("Manual search")
                        focusPolicy: Qt.NoFocus
                        leftPadding: 14
                        rightPadding: 14
                        topPadding: 7
                        bottomPadding: 7
                        scale: manualToggleBtn.pressed ? 0.96 : 1.0
                        Behavior on scale { NumberAnimation { duration: 80 } }
                        onClicked: {
                            sheet.showManualSearch = !sheet.showManualSearch
                            if (sheet.showManualSearch)
                                manualQueryField.forceActiveFocus()
                            else
                                manualQueryField.focus = false
                        }
                        background: Rectangle {
                            z: 0
                            implicitHeight: 30
                            radius: 15
                            color: sheet.showManualSearch
                                ? Qt.rgba(sheet.fgColor.r, sheet.fgColor.g, sheet.fgColor.b, sheet.isLight ? 0.10 : 0.14)
                                : (manualToggleBtn.hovered ? sheet.controlHover : sheet.controlFill)
                            border.color: sheet.hairlineColor
                            border.width: 1
                        }
                        contentItem: Label {
                            z: 1
                            text: manualToggleBtn.text
                            font.pixelSize: 12
                            font.weight: sheet.showManualSearch ? Font.DemiBold : Font.Medium
                            color: sheet.fgColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }

                    Item { Layout.fillWidth: true }
                }

                // Expanded raw release list (inset hairline rows)
                Rectangle {
                    id: rawReleasesCol
                    Layout.fillWidth: true
                    radius: 16
                    visible: !sheet.loading && sheet.showAllReleases && sheet.releases.length > 0
                    color: sheet.isLight ? Qt.rgba(0, 0, 0, 0.025) : Qt.rgba(1, 1, 1, 0.04)
                    border.width: 1
                    border.color: sheet.hairlineColor
                    implicitHeight: rawInnerCol.implicitHeight + 8

                    onVisibleChanged: {
                        if (visible && sheet.opened) {
                            rawReleasesCol.opacity = 0.08
                            rawFadeAnim.restart()
                        } else {
                            rawFadeAnim.stop()
                        }
                    }
                    NumberAnimation { id: rawFadeAnim; target: rawReleasesCol; property: "opacity"; to: 1.0; duration: 180; easing.type: Easing.OutCubic }

                    ColumnLayout {
                        id: rawInnerCol
                        anchors.fill: parent
                        anchors.topMargin: 4
                        anchors.bottomMargin: 4
                        spacing: 0

                        Repeater {
                            model: sheet.releases
                            delegate: Item {
                                id: relRow
                                required property int index
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: relCol.implicitHeight + 24

                                ColumnLayout {
                                    id: relCol
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    anchors.topMargin: 12
                                    anchors.bottomMargin: 12
                                    spacing: 8

                                    Label {
                                        Layout.fillWidth: true
                                        text: relRow.modelData.title || ""
                                        color: sheet.fgColor
                                        font.weight: Font.Medium
                                        font.pixelSize: 12
                                        lineHeight: 1.25
                                        wrapMode: Text.WordWrap
                                        horizontalAlignment: Text.AlignLeft
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            text: {
                                                let parts = [sheet.audioBadgeLabel(relRow.modelData)]
                                                if (relRow.modelData.resolution)
                                                    parts.push(relRow.modelData.resolution)
                                                if (relRow.modelData.sizeText)
                                                    parts.push(relRow.modelData.sizeText)
                                                parts.push(qsTr("%1 seeders").arg(relRow.modelData.seeders || 0))
                                                if (relRow.modelData.trusted)
                                                    parts.push(qsTr("Trusted"))
                                                return parts.join(" · ")
                                            }
                                            font.pixelSize: 11
                                            color: sheet.subtleColor
                                            elide: Text.ElideRight
                                            horizontalAlignment: Text.AlignLeft
                                        }

                                        ActionPill {
                                            borderless: true
                                            pillHeight: 28
                                            hPad: 20
                                            fontSize: 11
                                            text: qsTr("Copy magnet")
                                            textColor: sheet.subtleColor
                                            onClicked: sheet.copyMagnetRequested(relRow.modelData.magnetLink)
                                        }

                                        ActionPill {
                                            visible: sheet.torrentAvailable
                                            pillHeight: 28
                                            hPad: 22
                                            fontSize: 11
                                            text: qsTr("Download")
                                            onClicked: sheet.downloadRequested(relRow.modelData)
                                        }

                                        ActionPill {
                                            primary: true
                                            pillHeight: 28
                                            hPad: 24
                                            fontSize: 11
                                            text: sheet.torrentAvailable ? qsTr("Stream") : qsTr("Open magnet")
                                            onClicked: {
                                                if (sheet.torrentAvailable)
                                                    sheet.streamRequested(relRow.modelData)
                                                else
                                                    sheet.openMagnetRequested(relRow.modelData.magnetLink)
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    height: 1
                                    visible: relRow.index < sheet.releases.length - 1
                                    color: sheet.hairlineColor
                                }
                            }
                        }
                    }
                }

                // Empty state
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 200
                    visible: !sheet.loading && sheet.errorText === "" && sheet.releases.length === 0

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 10

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 50
                            Layout.preferredHeight: 50
                            radius: 25
                            color: sheet.controlFill
                            border.width: 1
                            border.color: sheet.hairlineColor

                            AppIcon {
                                anchors.centerIn: parent
                                name: "search"
                                width: 20
                                height: 20
                                strokeWidth: 1.5
                                color: sheet.subtleColor
                            }
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("No seeded releases matched this episode.")
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: sheet.fgColor
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            visible: sheet.manualSearchSupported
                            text: qsTr("Try typing a custom Nyaa.si query above.")
                            font.pixelSize: 12
                            color: sheet.subtleColor
                        }
                    }
                }
            }
        }
    }
}
