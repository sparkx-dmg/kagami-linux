import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

Item {
    id: card
    property var animeData: ({})
    property bool selected: false
    property bool glassEffects: true
    property bool isLight: theme.light
    property color surfaceColor: theme.background
    property color hoverColor: theme.colors.selection
    property color accentColor: theme.accent
    property color accentFgColor: theme.accentForeground
    property color fgColor: theme.foreground
    property color borderColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.72)
    property color highlightColor: Qt.rgba(1, 1, 1, 0.24)
    property int cardRadius: Math.min(14, Math.max(10, theme.radius))
    property Item backdropItem: null

    signal clicked()

    readonly property alias posterItem: posterBox
    readonly property int posterRadius: Math.min(16, Math.max(12, card.cardRadius))
    readonly property bool useMultiEffect: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
    readonly property bool hovered: cardMouse.containsMouse
    readonly property bool pressed: cardMouse.pressed
    property real glareY: 0.18
    Behavior on glareY { SpringAnimation { spring: 4.0; damping: 0.44; mass: 0.7 } }
    readonly property string displayTitle: (animeData && animeData.displayTitle) ? animeData.displayTitle : ""
    readonly property string coverUrl: (animeData && animeData.localCoverUrl) ? animeData.localCoverUrl : ""
    readonly property int score: (animeData && animeData.averageScore) ? animeData.averageScore : 0
    readonly property int year: (animeData && animeData.seasonYear) ? animeData.seasonYear : 0
    readonly property int episodeCount: (animeData && animeData.episodes) ? animeData.episodes : 0
    readonly property bool inLibrary: !!(animeData && animeData.inLibrary)
    readonly property string formatText: (animeData && animeData.format) ? String(animeData.format) : ""

    implicitWidth: 172
    implicitHeight: 296

    scale: card.pressed ? 0.964 : (card.hovered ? 1.032 : 1.0)
    transformOrigin: Item.Center
    transform: Translate {
        y: card.pressed ? 0 : (card.hovered ? -5 : 0)
        Behavior on y { SpringAnimation { spring: 4.5; damping: 0.36; mass: 0.75 } }
    }
    Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.36; mass: 0.75 } }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Pure art-first rounded 2:3 poster (Apple TV+ style)
        Item {
            id: posterBox
            Layout.fillWidth: true
            Layout.fillHeight: true

            // True analytical Gaussian Apple shadows (huashu-design dual-layer)
            RectangularShadow {
                anchors.fill: parent
                visible: card.useMultiEffect
                radius: card.posterRadius
                offset: Qt.vector2d(0, card.hovered ? 14 : 6)
                blur: card.hovered ? 32 : 18
                spread: card.hovered ? -8 : -6
                color: card.isLight
                    ? Qt.rgba(29/255, 29/255, 31/255, card.hovered ? 0.18 : 0.10)
                    : Qt.rgba(0, 0, 0, card.hovered ? 0.50 : 0.30)
                Behavior on blur { NumberAnimation { duration: 220; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0] } }
                Behavior on spread { NumberAnimation { duration: 220; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0] } }
                Behavior on color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }
            }

            RectangularShadow {
                anchors.fill: parent
                visible: card.useMultiEffect
                radius: card.posterRadius
                offset: Qt.vector2d(0, 2)
                blur: 8
                spread: -2
                color: card.isLight
                    ? Qt.rgba(29/255, 29/255, 31/255, 0.06)
                    : Qt.rgba(0, 0, 0, 0.20)
            }

            RoundedImage {
                anchors.fill: parent
                source: card.coverUrl
                radius: card.posterRadius
                sourceWidth: 196
                sourceHeight: 294
                hasPlaceholder: true
                placeholderColor: card.isLight ? Qt.rgba(0, 0, 0, 0.045) : Qt.rgba(1, 1, 1, 0.045)
                placeholderText: card.displayTitle.length > 0 ? card.displayTitle.charAt(0).toUpperCase() : "?"
                placeholderTextColor: Qt.rgba(card.fgColor.r, card.fgColor.g, card.fgColor.b, 0.30)
                placeholderPixelSize: 34
            }

            // Cursor-reactive Apple TV+ parallax glare sweep on hover (zero FBOs)
            Rectangle {
                anchors.fill: parent
                radius: card.posterRadius
                opacity: card.hovered ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, Math.max(0.06, 0.22 - card.glareY * 0.14)) }
                    GradientStop { position: Math.max(0.18, Math.min(0.60, card.glareY * 0.65)); color: Qt.rgba(1, 1, 1, 0.04) }
                    GradientStop { position: 0.72; color: "transparent" }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.24) }
                }
            }

            // Understated frosted score pill (top-right)
            Rectangle {
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 9
                visible: card.score > 0
                radius: 10
                color: Qt.rgba(0.05, 0.05, 0.07, 0.68)
                border.color: Qt.rgba(1, 1, 1, 0.18)
                border.width: 1
                implicitWidth: scoreRow.implicitWidth + 12
                implicitHeight: 20

                RowLayout {
                    id: scoreRow
                    anchors.centerIn: parent
                    spacing: 3

                    AppIcon {
                        name: "star"
                        filled: true
                        Layout.preferredWidth: 9
                        Layout.preferredHeight: 9
                        strokeWidth: 1.5
                        color: Qt.rgba(1, 1, 1, 0.90)
                    }

                    Label {
                        text: (card.score / 10.0).toLocaleString(Qt.locale(), 'f', 1)
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        color: "#ffffff"
                    }
                }
            }

            // Understated frosted saved badge (top-left)
            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.margins: 9
                visible: card.inLibrary
                radius: 10
                color: Qt.rgba(0.05, 0.05, 0.07, 0.70)
                border.color: Qt.rgba(1, 1, 1, 0.22)
                border.width: 1
                implicitWidth: savedRow.implicitWidth + 11
                implicitHeight: 20

                RowLayout {
                    id: savedRow
                    anchors.centerIn: parent
                    spacing: 3

                    AppIcon {
                        name: "bookmark"
                        filled: true
                        Layout.preferredWidth: 9
                        Layout.preferredHeight: 9
                        strokeWidth: 1.5
                        color: "#ffffff"
                    }

                    Label {
                        text: qsTr("Saved")
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        color: "#ffffff"
                    }
                }
            }

            // Centered translucent glass play glyph on hover
            Rectangle {
                anchors.centerIn: parent
                width: 46
                height: 46
                radius: 23
                color: Qt.rgba(0.08, 0.08, 0.10, 0.56)
                border.color: Qt.rgba(1, 1, 1, 0.34)
                border.width: 1
                opacity: card.hovered ? 1.0 : 0.0
                scale: card.pressed ? 0.90 : (card.hovered ? 1.0 : 0.84)
                Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: 170; easing.type: Easing.OutQuint } }

                AppIcon {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 1.5
                    name: "play"
                    filled: true
                    width: 16
                    height: 16
                    color: "#ffffff"
                }
            }

            // Crisp concentric inner specular hairline rim
            Rectangle {
                anchors.fill: parent
                radius: card.posterRadius
                color: "transparent"
                border.width: card.selected ? 2 : 1
                border.color: card.selected
                    ? card.accentColor
                    : (card.hovered
                        ? (card.isLight ? Qt.rgba(0, 0, 0, 0.22) : Qt.rgba(1, 1, 1, 0.36))
                        : (card.isLight ? Qt.rgba(0, 0, 0, 0.09) : Qt.rgba(1, 1, 1, 0.13)))
                Behavior on border.color { ColorAnimation { duration: 160; easing.type: Easing.OutCubic } }
            }
        }

        // Open-canvas Apple TV+ caption directly beneath the poster (no boxy footer)
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            Layout.minimumHeight: 54
            Layout.maximumHeight: 54
            Layout.leftMargin: 2
            Layout.rightMargin: 2
            Layout.topMargin: 9
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: card.displayTitle
                font.pixelSize: 13
                font.weight: Font.DemiBold
                font.letterSpacing: -0.1
                color: card.fgColor
                maximumLineCount: 2
                lineHeight: 1.14
                wrapMode: Text.WordWrap
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignLeft
            }

            Label {
                Layout.fillWidth: true
                text: {
                    var parts = []
                    if (card.year > 0)
                        parts.push(String(card.year))
                    if (card.episodeCount > 0)
                        parts.push(qsTr("%1 ep").arg(card.episodeCount))
                    else if (card.formatText.length > 0)
                        parts.push(card.formatText)
                    return parts.join(" · ")
                }
                font.pixelSize: 11
                color: card.subtleColor
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignLeft
                visible: text.length > 0
            }

            Item { Layout.fillHeight: true }
        }
    }

    MouseArea {
        id: cardMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onPositionChanged: function(mouse) {
            if (height > 1)
                card.glareY = Math.max(0, Math.min(1, mouse.y / height))
        }
        onExited: card.glareY = 0.18
        onClicked: card.clicked()
    }
}
