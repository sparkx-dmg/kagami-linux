import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes

Flickable {
    id: settingsScroll
    property bool activePage: false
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
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.60)
    property color highlightColor: Qt.rgba(1, 1, 1, 0.24)
    property color dangerColor: theme.colors.red !== undefined ? theme.colors.red : "#ff453a"
    property color successColor: theme.colors.green !== undefined ? theme.colors.green : "#30d158"
    property int effRadius: theme.radius
    property Item backdropItem: null

    signal backRequested()
    signal showShortcutsRequested()

    readonly property int pad: width >= 760 ? 32 : 16
    readonly property color hairlineColor: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.08 : 0.09)
    readonly property color controlFill: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.05 : 0.07)
    readonly property color controlHover: Qt.rgba(fgColor.r, fgColor.g, fgColor.b, isLight ? 0.09 : 0.12)
    readonly property int cardRadius: 16

    onActivePageChanged: {
        if (activePage)
            backend.refreshDiagnostics()
    }

    onVisibleChanged: {
        if (visible && !activePage)
            backend.refreshDiagnostics()
    }

    readonly property var themePresets: [
        {
            id: "omarchy",
            label: qsTr("Omarchy"),
            bg: theme.background,
            sidebar: Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.06)),
            card: Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)),
            acc: theme.accent,
            accFg: theme.accentForeground,
            fg: theme.foreground,
            light: theme.light
        },
        {
            id: "graphite",
            label: qsTr("Graphite"),
            bg: "#0a0a0c",
            sidebar: "#141416",
            card: "#1c1c1e",
            acc: "#0a84ff",
            accFg: "#ffffff",
            fg: "#f5f5f7",
            light: false
        },
        {
            id: "silver",
            label: qsTr("Silver"),
            bg: "#0c0c0e",
            sidebar: "#131315",
            card: "#1a1a1d",
            acc: "#e5e5ea",
            accFg: "#0d0d0f",
            fg: "#f5f5f7",
            light: false
        },
        {
            id: "porcelain",
            label: qsTr("Porcelain"),
            bg: "#f5f5f7",
            sidebar: "#ebebf0",
            card: "#ffffff",
            acc: "#0071e3",
            accFg: "#ffffff",
            fg: "#1d1d1f",
            light: true
        },
        {
            id: "linen",
            label: qsTr("Linen"),
            bg: "#f6f3ee",
            sidebar: "#ece7de",
            card: "#fffdf9",
            acc: "#8c5a32",
            accFg: "#ffffff",
            fg: "#1d1b18",
            light: true
        }
    ]

    // Reusable inset row label pair (heading + subtle description)
    component SettingLabelPair: ColumnLayout {
        property string heading: ""
        property string description: ""
        property color descriptionColor: settingsScroll.subtleColor
        Layout.fillWidth: true
        spacing: 2

        Label {
            Layout.fillWidth: true
            text: parent.heading
            font.pixelSize: 14
            font.weight: Font.Medium
            color: settingsScroll.fgColor
            horizontalAlignment: Text.AlignLeft
        }
        Label {
            Layout.fillWidth: true
            text: parent.description
            font.pixelSize: 12
            color: parent.descriptionColor
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignLeft
        }
    }

    // Reusable rounded pill action button for Settings rows
    component SettingsPillButton: Rectangle {
        id: spb
        property string text: ""
        property bool activeBtn: true
        signal clicked()

        Layout.preferredWidth: spbLbl.implicitWidth + 24
        Layout.preferredHeight: 30
        radius: 15
        opacity: activeBtn ? 1.0 : 0.45
        color: (activeBtn && spbMouse.containsMouse) ? settingsScroll.controlHover : settingsScroll.controlFill
        border.width: 1
        border.color: settingsScroll.hairlineColor
        scale: spbMouse.pressed && activeBtn ? 0.96 : 1.0
        Behavior on scale { NumberAnimation { duration: 80 } }

        Label {
            id: spbLbl
            anchors.centerIn: parent
            text: spb.text
            font.pixelSize: 12
            font.weight: Font.Medium
            color: settingsScroll.fgColor
        }

        MouseArea {
            id: spbMouse
            anchors.fill: parent
            enabled: spb.activeBtn
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: spb.clicked()
        }
    }

    // Authentic macOS / iOS 26 pill toggle (keeps "Switch" in class name for tests)
    component AppleSwitch: Item {
        id: sw
        property bool checked: false
        signal toggled(bool checked)

        implicitWidth: 44
        implicitHeight: 26
        width: 44
        height: 26

        Accessible.role: Accessible.CheckBox
        Accessible.checked: sw.checked

        Rectangle {
            id: track
            anchors.fill: parent
            radius: 13
            color: sw.checked
                ? settingsScroll.accentColor
                : (settingsScroll.isLight ? Qt.rgba(0, 0, 0, 0.14) : Qt.rgba(1, 1, 1, 0.18))
            border.width: 1
            border.color: sw.checked
                ? Qt.rgba(0, 0, 0, settingsScroll.isLight ? 0.06 : 0.12)
                : Qt.rgba(settingsScroll.fgColor.r, settingsScroll.fgColor.g, settingsScroll.fgColor.b, 0.08)
            Behavior on color { ColorAnimation { duration: 190; easing.type: Easing.OutQuint } }
        }

        // Crisp analytical Gaussian shadow beneath AppleSwitch knob
        RectangularShadow {
            x: knob.x
            y: knob.y
            width: knob.width
            height: knob.height
            radius: knob.radius
            offset: Qt.vector2d(0, 1.5)
            blur: 5
            spread: -0.5
            color: Qt.rgba(0, 0, 0, settingsScroll.isLight ? 0.18 : 0.34)
            visible: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
        }

        Rectangle {
            id: knob
            y: 2
            width: swMouse.pressed ? 26 : 22
            height: 22
            radius: 11
            x: sw.checked ? (sw.width - width - 2) : 2
            color: "#ffffff"
            border.width: 0.5
            border.color: Qt.rgba(0, 0, 0, 0.08)
            Behavior on x { SpringAnimation { spring: 5.4; damping: 0.36; mass: 0.68 } }
            Behavior on width { SpringAnimation { spring: 5.2; damping: 0.42; mass: 0.68 } }
        }

        MouseArea {
            id: swMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: sw.toggled(!sw.checked)
        }
    }

    // Authentic macOS pop-up menu button with frosted rounded menu
    component ApplePopUpButton: Item {
        id: popBtn
        property var model: []
        property int currentIndex: 0
        signal activated(int index)

        readonly property string currentText: (currentIndex >= 0 && currentIndex < model.length) ? String(model[currentIndex]) : ""

        implicitWidth: 142
        implicitHeight: 30
        Layout.preferredWidth: 142
        Layout.preferredHeight: 30

        Rectangle {
            anchors.fill: parent
            radius: 9
            color: popMenu.opened || popMouse.containsMouse
                ? settingsScroll.controlHover
                : settingsScroll.controlFill
            border.width: 1
            border.color: popMenu.opened
                ? Qt.rgba(settingsScroll.accentColor.r, settingsScroll.accentColor.g, settingsScroll.accentColor.b, 0.50)
                : settingsScroll.hairlineColor
            scale: popMouse.pressed ? 0.98 : 1.0
            Behavior on scale { NumberAnimation { duration: 80 } }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 11
                anchors.rightMargin: 9
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    text: popBtn.currentText
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: settingsScroll.fgColor
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignLeft
                }

                // Refined double up/down chevron glyph
                Shape {
                    Layout.preferredWidth: 10
                    Layout.preferredHeight: 14
                    preferredRendererType: Shape.CurveRenderer

                    ShapePath {
                        fillColor: "transparent"
                        strokeColor: settingsScroll.subtleColor
                        strokeWidth: 1.5
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        PathSvg { path: "M2 5.2 L5 2.2 L8 5.2 M2 8.8 L5 11.8 L8 8.8" }
                    }
                }
            }
        }

        MouseArea {
            id: popMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: popMenu.opened ? popMenu.close() : popMenu.open()
        }

        Popup {
            id: popMenu
            y: popBtn.height + 5
            x: popBtn.width - width
            width: Math.max(popBtn.width, 152)
            padding: 5
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

            enter: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 140; easing.type: Easing.OutCubic }
                    NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 160; easing.type: Easing.OutQuint }
                }
            }
            exit: Transition {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 100; easing.type: Easing.InCubic }
            }

            background: GlassSurface {
                radius: 12
                glassEnabled: settingsScroll.glassEffects
                isLight: settingsScroll.isLight
                surfaceColor: settingsScroll.surfaceColor
                borderColor: settingsScroll.borderColor
                highlightColor: settingsScroll.highlightColor
                backdropItem: settingsScroll.backdropItem
                elevated: true
                fillOpacity: settingsScroll.isLight ? 0.86 : 0.78
            }

            contentItem: Column {
                spacing: 2

                Repeater {
                    model: popBtn.model
                    delegate: Rectangle {
                        id: popRow
                        required property int index
                        required property var modelData
                        readonly property bool isCurrent: index === popBtn.currentIndex
                        width: popMenu.availableWidth
                        height: 30
                        radius: 7
                        color: popRowMouse.containsMouse
                            ? settingsScroll.accentColor
                            : "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 10
                            spacing: 6

                            AppIcon {
                                name: "check"
                                Layout.preferredWidth: 12
                                Layout.preferredHeight: 12
                                color: popRowMouse.containsMouse
                                    ? settingsScroll.accentFgColor
                                    : settingsScroll.fgColor
                                opacity: popRow.isCurrent ? 1.0 : 0.0
                            }

                            Label {
                                Layout.fillWidth: true
                                text: String(popRow.modelData)
                                font.pixelSize: 13
                                font.weight: popRow.isCurrent ? Font.Medium : Font.Normal
                                color: popRowMouse.containsMouse
                                    ? settingsScroll.accentFgColor
                                    : settingsScroll.fgColor
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignLeft
                            }
                        }

                        MouseArea {
                            id: popRowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                popMenu.close()
                                popBtn.activated(popRow.index)
                            }
                        }
                    }
                }
            }
        }
    }

    clip: true
    contentWidth: width
    contentHeight: settingsOuter.implicitHeight + 96
    boundsBehavior: Flickable.DragAndOvershootBounds
    ScrollBar.vertical: ScrollBar {}

    ColumnLayout {
        id: settingsOuter
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: settingsScroll.topInset > 0 ? (settingsScroll.topInset + 16) : 22
        width: Math.min(parent.width - settingsScroll.pad * 2, 740)
        spacing: 20

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                radius: 17
                color: backMouse.containsMouse ? settingsScroll.controlHover : settingsScroll.controlFill
                border.width: 1
                border.color: settingsScroll.hairlineColor
                scale: backMouse.pressed ? 0.92 : 1.0
                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                AppIcon {
                    anchors.centerIn: parent
                    name: settingsScroll.rightToLeft ? "chevronRight" : "chevronLeft"
                    width: 15
                    height: 15
                    color: settingsScroll.fgColor
                }

                MouseArea {
                    id: backMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: settingsScroll.backRequested()
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Settings")
                font.pixelSize: 28
                font.weight: Font.DemiBold
                font.letterSpacing: -0.6
                color: settingsScroll.fgColor
                horizontalAlignment: Text.AlignLeft
            }
        }

        // ---- Appearance ----
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.leftMargin: 4
                text: qsTr("Appearance")
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: settingsScroll.subtleColor
                horizontalAlignment: Text.AlignLeft
            }

            GlassSurface {
                Layout.fillWidth: true
                radius: settingsScroll.cardRadius
                glassEnabled: settingsScroll.glassEffects
                isLight: settingsScroll.isLight
                surfaceColor: settingsScroll.surfaceColor
                borderColor: settingsScroll.borderColor
                highlightColor: settingsScroll.highlightColor
                backdropItem: settingsScroll.backdropItem
                fillOpacity: settingsScroll.backdropItem ? (settingsScroll.isLight ? 0.68 : 0.56) : (settingsScroll.isLight ? 0.78 : 0.62)
                implicitHeight: appearanceCol.implicitHeight + 32

                ColumnLayout {
                    id: appearanceCol
                    anchors.fill: parent
                    anchors.topMargin: 16
                    anchors.bottomMargin: 16
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 16

                    // 5 Miniature macOS window mockups (responsive single balanced row)
                    Flow {
                        id: themeTileFlow
                        Layout.fillWidth: true
                        spacing: 10
                        readonly property int idealW: Math.floor((width - spacing * 4) / 5)
                        readonly property int tileW: idealW >= 92 ? Math.min(132, idealW) : Math.max(92, Math.floor((width - spacing * 2) / 3))
                        readonly property int tileH: Math.round(tileW * 0.62)

                        Repeater {
                            model: settingsScroll.themePresets
                            delegate: Item {
                                id: swatchTile
                                required property var modelData
                                readonly property bool active: backend.uiTheme === modelData.id
                                readonly property color swBg: modelData.bg
                                readonly property color swSidebar: modelData.sidebar
                                readonly property color swCard: modelData.card
                                readonly property color swAcc: modelData.acc
                                readonly property color swAccFg: modelData.accFg
                                readonly property color swFg: modelData.fg
                                readonly property bool swLight: !!modelData.light
                                objectName: "themeTile_" + modelData.id
                                width: themeTileFlow.tileW
                                height: themeTileFlow.tileH + 22

                                // Miniature macOS window mockup
                                Rectangle {
                                    id: winMockup
                                    anchors.top: parent.top
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: themeTileFlow.tileW
                                    height: themeTileFlow.tileH
                                    radius: 13
                                    color: swatchTile.swBg
                                    border.width: swatchTile.active ? 2 : 1
                                    border.color: swatchTile.active
                                        ? swatchTile.swAcc
                                        : (swMouse.containsMouse
                                            ? Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, 0.28)
                                            : Qt.rgba(settingsScroll.fgColor.r, settingsScroll.fgColor.g, settingsScroll.fgColor.b, 0.14))
                                    clip: true
                                    scale: swMouse.pressed ? 0.96 : (swMouse.containsMouse ? 1.02 : 1.0)
                                    transformOrigin: Item.Center
                                    Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

                                    // Left miniature frosted sidebar (concentric rounded left corners)
                                    Rectangle {
                                        readonly property real bw: winMockup.border.width
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.topMargin: bw
                                        anchors.bottomMargin: bw
                                        anchors.leftMargin: bw
                                        width: 32
                                        color: swatchTile.swSidebar
                                        topLeftRadius: Math.max(0, winMockup.radius - bw)
                                        bottomLeftRadius: Math.max(0, winMockup.radius - bw)
                                        topRightRadius: 0
                                        bottomRightRadius: 0

                                        // Tiny macOS traffic light dots
                                        Row {
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.topMargin: 8
                                            anchors.leftMargin: 6
                                            spacing: 2.5

                                            Rectangle { width: 4; height: 4; radius: 2; color: "#ff5f57"; opacity: 0.85 }
                                            Rectangle { width: 4; height: 4; radius: 2; color: "#febc2e"; opacity: 0.85 }
                                            Rectangle { width: 4; height: 4; radius: 2; color: "#28c840"; opacity: 0.85 }
                                        }

                                        // Tiny sidebar nav dashes
                                        Column {
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.topMargin: 20
                                            anchors.leftMargin: 6
                                            anchors.rightMargin: 6
                                            spacing: 5

                                            Rectangle {
                                                width: parent.width
                                                height: 6
                                                radius: 3
                                                color: Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, swatchTile.swLight ? 0.12 : 0.16)
                                            }
                                            Rectangle {
                                                width: parent.width * 0.78
                                                height: 4
                                                radius: 2
                                                color: Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, 0.16)
                                            }
                                            Rectangle {
                                                width: parent.width * 0.64
                                                height: 4
                                                radius: 2
                                                color: Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, 0.12)
                                            }
                                        }

                                        // 1px vertical sidebar divider
                                        Rectangle {
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            anchors.right: parent.right
                                            width: 1
                                            color: Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, swatchTile.swLight ? 0.08 : 0.08)
                                        }
                                    }

                                    // Right miniature content canvas
                                    Item {
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 32

                                        // Mini hero shelf banner
                                        Rectangle {
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.topMargin: 9
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 8
                                            height: 24
                                            radius: 5
                                            color: swatchTile.swCard
                                            border.width: 0.5
                                            border.color: Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, 0.10)

                                            Rectangle {
                                                anchors.bottom: parent.bottom
                                                anchors.left: parent.left
                                                anchors.margins: 5
                                                width: 24
                                                height: 6
                                                radius: 3
                                                color: swatchTile.swAcc
                                            }
                                        }

                                        // Two mini 2:3 poster cards
                                        Row {
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.topMargin: 38
                                            anchors.leftMargin: 8
                                            spacing: 6

                                            Rectangle {
                                                width: 24
                                                height: 28
                                                radius: 4
                                                color: swatchTile.swCard
                                                border.width: 0.5
                                                border.color: Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, 0.10)
                                            }

                                            Rectangle {
                                                width: 24
                                                height: 28
                                                radius: 4
                                                color: swatchTile.swCard
                                                border.width: 0.5
                                                border.color: Qt.rgba(swatchTile.swFg.r, swatchTile.swFg.g, swatchTile.swFg.b, 0.10)
                                            }
                                        }
                                    }

                                    // Active check circle (top-right)
                                    Rectangle {
                                        visible: swatchTile.active
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.margins: 6
                                        width: 16
                                        height: 16
                                        radius: 8
                                        color: swatchTile.swAcc

                                        AppIcon {
                                            anchors.centerIn: parent
                                            name: "check"
                                            width: 9
                                            height: 9
                                            strokeWidth: 2.2
                                            color: swatchTile.swAccFg
                                        }
                                    }
                                }

                                // Label centered cleanly underneath mockup
                                Label {
                                    anchors.top: winMockup.bottom
                                    anchors.topMargin: 6
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    text: swatchTile.modelData.label
                                    font.pixelSize: 12
                                    font.weight: swatchTile.active ? Font.DemiBold : Font.Normal
                                    color: swatchTile.active ? settingsScroll.fgColor : settingsScroll.subtleColor
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                }

                                MouseArea {
                                    id: swMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.setUiTheme(swatchTile.modelData.id)
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: settingsScroll.hairlineColor }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        SettingLabelPair {
                            heading: qsTr("Liquid Glass")
                            description: qsTr("Translucent layered surfaces with specular edge highlights.")
                        }

                        AppleSwitch {
                            objectName: "glassEffectsSwitch"
                            checked: backend.glassEffects
                            onToggled: function(c) { backend.setGlassEffects(c) }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: settingsScroll.hairlineColor
                        opacity: backend.glassEffects ? 1.0 : 0.45
                        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 14
                        enabled: backend.glassEffects
                        opacity: backend.glassEffects ? 1.0 : 0.45
                        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                        SettingLabelPair {
                            heading: qsTr("Glass opacity")
                            description: qsTr("Adjust how translucent layered glass surfaces appear.")
                        }

                        // Sleek Apple-style horizontal pill slider
                        Item {
                            id: opacitySlider
                            objectName: "glassOpacitySlider"
                            Layout.preferredWidth: 152
                            Layout.preferredHeight: 28
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter

                            readonly property real minVal: 0.10
                            readonly property real maxVal: 0.95
                            readonly property real thumbSize: 18
                            readonly property real trackInset: thumbSize * 0.5
                            readonly property real usableW: Math.max(1, width - thumbSize)
                            readonly property real ratio: Math.max(0.0, Math.min(1.0, (backend.glassOpacity - minVal) / (maxVal - minVal)))
                            readonly property real thumbCenterX: trackInset + ratio * usableW
                            readonly property bool gpuShadow: settingsScroll.GraphicsInfo.api !== GraphicsInfo.Software
                                && settingsScroll.GraphicsInfo.api !== GraphicsInfo.Unknown

                            function updateFromX(mx) {
                                const t = Math.max(0.0, Math.min(1.0, (mx - trackInset) / usableW))
                                const raw = minVal + t * (maxVal - minVal)
                                const snapped = Math.round(raw * 100) / 100
                                backend.setGlassOpacity(snapped)
                            }

                            // Pill track background
                            Rectangle {
                                id: sliderTrack
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: opacitySlider.trackInset - 3
                                anchors.rightMargin: opacitySlider.trackInset - 3
                                height: 6
                                radius: 3
                                color: settingsScroll.controlFill
                                border.width: 1
                                border.color: settingsScroll.hairlineColor

                                // Active accent fill
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: Math.max(height, Math.min(parent.width, (opacitySlider.thumbCenterX - (opacitySlider.trackInset - 3))))
                                    radius: 3
                                    color: settingsScroll.accentColor
                                }
                            }

                            // Soft GPU elevation shadow beneath white thumb
                            RectangularShadow {
                                visible: opacitySlider.gpuShadow
                                x: sliderThumb.x
                                y: sliderThumb.y
                                width: sliderThumb.width
                                height: sliderThumb.height
                                radius: 9
                                offset: Qt.vector2d(0, 1.5)
                                blur: 8
                                spread: -1
                                color: Qt.rgba(0, 0, 0, settingsScroll.isLight ? 0.22 : 0.42)
                            }

                            // Tactile circular white thumb
                            Rectangle {
                                id: sliderThumb
                                objectName: "glassOpacityThumb"
                                x: opacitySlider.thumbCenterX - width * 0.5
                                anchors.verticalCenter: parent.verticalCenter
                                width: opacitySlider.thumbSize
                                height: opacitySlider.thumbSize
                                radius: 9
                                color: "#ffffff"
                                border.width: 0.75
                                border.color: Qt.rgba(0, 0, 0, settingsScroll.isLight ? 0.14 : 0.24)
                                scale: sliderMouse.pressed ? 1.12 : (sliderMouse.containsMouse ? 1.06 : 1.0)
                                transformOrigin: Item.Center
                                Behavior on scale { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
                            }

                            MouseArea {
                                id: sliderMouse
                                anchors.fill: parent
                                anchors.leftMargin: -4
                                anchors.rightMargin: -4
                                hoverEnabled: true
                                preventStealing: true
                                cursorShape: Qt.PointingHandCursor
                                onPressed: function(mouse) { opacitySlider.updateFromX(mouse.x - 4) }
                                onPositionChanged: function(mouse) {
                                    if (pressed)
                                        opacitySlider.updateFromX(mouse.x - 4)
                                }
                            }
                        }

                        // Fixed-width live percentage pill (matches Memory usage pill styling)
                        Rectangle {
                            radius: 9
                            color: settingsScroll.controlFill
                            border.width: 1
                            border.color: settingsScroll.hairlineColor
                            Layout.preferredWidth: 50
                            Layout.preferredHeight: 28
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter

                            Label {
                                anchors.centerIn: parent
                                text: qsTr("%1%").arg(Math.round(backend.glassOpacity * 100))
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: settingsScroll.fgColor
                            }
                        }
                    }
                }
            }
        }

        // ---- Display & Playback ----
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.leftMargin: 4
                text: qsTr("Display & Playback")
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: settingsScroll.subtleColor
                horizontalAlignment: Text.AlignLeft
            }

            GlassSurface {
                Layout.fillWidth: true
                radius: settingsScroll.cardRadius
                glassEnabled: settingsScroll.glassEffects
                isLight: settingsScroll.isLight
                surfaceColor: settingsScroll.surfaceColor
                borderColor: settingsScroll.borderColor
                highlightColor: settingsScroll.highlightColor
                backdropItem: settingsScroll.backdropItem
                fillOpacity: settingsScroll.backdropItem ? (settingsScroll.isLight ? 0.68 : 0.56) : (settingsScroll.isLight ? 0.78 : 0.62)
                implicitHeight: displaySettings.implicitHeight + 28

                ColumnLayout {
                    id: displaySettings
                    anchors.fill: parent
                    anchors.topMargin: 14
                    anchors.bottomMargin: 14
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 13

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        SettingLabelPair {
                            heading: qsTr("Title language")
                            description: qsTr("Choose whether anime titles prefer Romaji or English.")
                        }

                        ApplePopUpButton {
                            id: titleLangBox
                            objectName: "titleLangBox"
                            model: [qsTr("Romaji"), qsTr("English")]
                            currentIndex: backend.titleLanguage === "english" ? 1 : 0
                            onActivated: function(idx) { backend.setTitleLanguage(idx === 1 ? "english" : "romaji") }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: settingsScroll.hairlineColor }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        SettingLabelPair {
                            heading: qsTr("Preferred quality")
                            description: qsTr("Used to rank and auto-pick releases when streaming.")
                        }

                        ApplePopUpButton {
                            model: ["1080p", "720p", "480p", "360p"]
                            currentIndex: Math.max(0, model.indexOf(backend.preferredQuality))
                            onActivated: function(idx) { backend.setPreferredQuality(model[idx]) }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: settingsScroll.hairlineColor }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        SettingLabelPair {
                            heading: qsTr("Subtitle language")
                            description: qsTr("Preferred subtitle track requested from mpv.")
                        }

                        ApplePopUpButton {
                            readonly property var codes: ["en", "ja", "none"]
                            model: [qsTr("English"), qsTr("Japanese"), qsTr("None")]
                            currentIndex: Math.max(0, codes.indexOf(backend.subtitleLanguage))
                            onActivated: function(idx) { backend.setSubtitleLanguage(codes[idx]) }
                        }
                    }
                }
            }
        }

        // ---- Performance & Storage ----
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.leftMargin: 4
                text: qsTr("Performance & Storage")
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: settingsScroll.subtleColor
                horizontalAlignment: Text.AlignLeft
            }

            GlassSurface {
                Layout.fillWidth: true
                radius: settingsScroll.cardRadius
                glassEnabled: settingsScroll.glassEffects
                isLight: settingsScroll.isLight
                surfaceColor: settingsScroll.surfaceColor
                borderColor: settingsScroll.borderColor
                highlightColor: settingsScroll.highlightColor
                backdropItem: settingsScroll.backdropItem
                fillOpacity: settingsScroll.backdropItem ? (settingsScroll.isLight ? 0.68 : 0.56) : (settingsScroll.isLight ? 0.78 : 0.62)
                implicitHeight: perfCol.implicitHeight + 28

                ColumnLayout {
                    id: perfCol
                    anchors.fill: parent
                    anchors.topMargin: 14
                    anchors.bottomMargin: 14
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 13

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        SettingLabelPair {
                            heading: qsTr("Memory usage")
                            description: qsTr("Current resident memory (RSS) reported by the OS.")
                        }

                        Rectangle {
                            radius: 9
                            color: settingsScroll.controlFill
                            border.width: 1
                            border.color: settingsScroll.hairlineColor
                            Layout.preferredWidth: memLbl.implicitWidth + 18
                            Layout.preferredHeight: 28
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter

                            Label {
                                id: memLbl
                                anchors.centerIn: parent
                                text: qsTr("%1 MB").arg(backend.memoryUsageMb.toLocaleString(Qt.locale(), 'f', 1))
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: settingsScroll.fgColor
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: settingsScroll.hairlineColor }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        SettingLabelPair {
                            heading: qsTr("Image cache")
                            description: qsTr("Locally cached cover and banner artwork.")
                        }

                        Rectangle {
                            radius: 9
                            color: settingsScroll.controlFill
                            border.width: 1
                            border.color: settingsScroll.hairlineColor
                            Layout.preferredWidth: cacheLbl.implicitWidth + 18
                            Layout.preferredHeight: 28
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter

                            Label {
                                id: cacheLbl
                                anchors.centerIn: parent
                                text: backend.formatBytes(backend.imageCacheBytes)
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: settingsScroll.fgColor
                            }
                        }

                        SettingsPillButton {
                            id: clearCacheBtn
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            text: qsTr("Clear image cache")
                            activeBtn: backend.imageCacheBytes > 0
                            onClicked: backend.clearImageCache()
                        }
                    }
                }
            }
        }

        // ---- Downloads & Privacy ----
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.leftMargin: 4
                text: qsTr("Downloads & Privacy")
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: settingsScroll.subtleColor
                horizontalAlignment: Text.AlignLeft
            }

            GlassSurface {
                Layout.fillWidth: true
                radius: settingsScroll.cardRadius
                glassEnabled: settingsScroll.glassEffects
                isLight: settingsScroll.isLight
                surfaceColor: settingsScroll.surfaceColor
                borderColor: settingsScroll.borderColor
                highlightColor: settingsScroll.highlightColor
                backdropItem: settingsScroll.backdropItem
                fillOpacity: settingsScroll.backdropItem ? (settingsScroll.isLight ? 0.68 : 0.56) : (settingsScroll.isLight ? 0.78 : 0.62)
                implicitHeight: downloadSettings.implicitHeight + 28

                ColumnLayout {
                    id: downloadSettings
                    anchors.fill: parent
                    anchors.topMargin: 14
                    anchors.bottomMargin: 14
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 13

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        SettingLabelPair {
                            heading: qsTr("Wi-Fi only")
                            description: backend.meteredConnection
                                ? qsTr("Current network is detected as metered.")
                                : qsTr("Pause new downloads automatically on metered networks.")
                            descriptionColor: backend.meteredBlocked
                                ? (settingsScroll.isLight ? Qt.darker(settingsScroll.accentColor, 1.18) : settingsScroll.accentColor)
                                : settingsScroll.subtleColor
                        }

                        SettingsPillButton {
                            visible: backend.meteredBlocked
                            text: qsTr("Allow once")
                            onClicked: backend.allowMeteredOnce()
                        }

                        AppleSwitch {
                            checked: backend.wifiOnly
                            onToggled: function(c) { backend.setWifiOnly(c) }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: settingsScroll.hairlineColor }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        SettingLabelPair {
                            heading: qsTr("Seed after completion")
                            description: qsTr("Keep uploading completed episodes to help other peers.")
                        }

                        AppleSwitch {
                            checked: backend.seedAfterComplete
                            onToggled: function(c) { backend.setSeedAfterComplete(c) }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: settingsScroll.hairlineColor }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        AppIcon {
                            name: "shield"
                            Layout.preferredWidth: 15
                            Layout.preferredHeight: 15
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 1
                            color: settingsScroll.subtleColor
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("No accounts or analytics. Watch history and library stay on this device. BitTorrent exposes your IP address to peers and uploads while downloading.")
                            color: settingsScroll.subtleColor
                            font.pixelSize: 12
                            lineHeight: 1.38
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignLeft
                        }
                    }
                }
            }
        }

        // ---- About ----
        GlassSurface {
            Layout.fillWidth: true
            radius: settingsScroll.cardRadius
            glassEnabled: settingsScroll.glassEffects
            isLight: settingsScroll.isLight
            surfaceColor: settingsScroll.surfaceColor
            borderColor: settingsScroll.borderColor
            highlightColor: settingsScroll.highlightColor
            backdropItem: settingsScroll.backdropItem
            fillOpacity: settingsScroll.backdropItem ? (settingsScroll.isLight ? 0.68 : 0.56) : (settingsScroll.isLight ? 0.78 : 0.62)
            implicitHeight: aboutRow.implicitHeight + 28

            RowLayout {
                id: aboutRow
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                anchors.topMargin: 14
                anchors.bottomMargin: 14
                spacing: 14

                Rectangle {
                    Layout.preferredWidth: 42
                    Layout.preferredHeight: 42
                    radius: 11
                    color: Qt.rgba(settingsScroll.fgColor.r, settingsScroll.fgColor.g, settingsScroll.fgColor.b, 0.05)
                    border.width: 1
                    border.color: settingsScroll.hairlineColor

                    Image {
                        anchors.centerIn: parent
                        width: 30
                        height: 30
                        source: "qrc:/kagami.svg"
                        sourceSize.width: 60
                        sourceSize.height: 60
                        asynchronous: true
                        smooth: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Kagami 1.0.0")
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        color: settingsScroll.fgColor
                        horizontalAlignment: Text.AlignLeft
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Desktop anime discovery, tracking, and streaming via AniList, Nyaa.si, libtorrent, and mpv.")
                        font.pixelSize: 12
                        color: settingsScroll.subtleColor
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignLeft
                    }
                }

                SettingsPillButton {
                    text: qsTr("Shortcuts")
                    onClicked: settingsScroll.showShortcutsRequested()
                }
            }
        }
    }
}
