import QtQuick
import QtQuick.Effects

// Reusable anti-aliased rounded Image (GPU MultiEffect mask with software fallback).
Item {
    id: root
    property url source: ""
    property real radius: 10
    property int sourceWidth: 196
    property int sourceHeight: 294
    property bool cacheImage: true
    property int fillMode: Image.PreserveAspectCrop
    property bool fadeIn: true
    property color placeholderColor: "transparent"
    property color rimColor: "transparent"
    property real rimWidth: 0
    property bool hasPlaceholder: false
    property string placeholderText: ""
    property color placeholderTextColor: "transparent"
    property int placeholderPixelSize: 32
    property alias status: img.status
    property alias imageItem: img

    readonly property bool useMultiEffect: GraphicsInfo.api !== GraphicsInfo.Software
        && GraphicsInfo.api !== GraphicsInfo.Unknown

    // Tonal rounded placeholder with subtle shimmer while loading and clean monogram on error/missing
    Rectangle {
        id: placeholderRect
        anchors.fill: parent
        radius: root.radius
        visible: (root.hasPlaceholder || root.placeholderColor.a > 0.001) && img.status !== Image.Ready
        color: root.placeholderColor
        clip: true

        Rectangle {
            id: shimmerSweep
            anchors.fill: parent
            radius: root.radius
            visible: img.status === Image.Loading
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.09) }
                GradientStop { position: 1.0; color: "transparent" }
            }
            opacity: 0.35
            SequentialAnimation on opacity {
                running: img.status === Image.Loading && root.visible
                loops: Animation.Infinite
                NumberAnimation { from: 0.25; to: 0.95; duration: 760; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.95; to: 0.25; duration: 760; easing.type: Easing.InOutSine }
            }
        }

        Column {
            anchors.centerIn: parent
            spacing: 6
            visible: img.status !== Image.Loading && root.placeholderText.length > 0

            AppIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: "film"
                width: Math.min(28, Math.max(16, Math.round(root.placeholderPixelSize * 0.72)))
                height: width
                color: root.placeholderTextColor
                opacity: 0.72
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.placeholderText
                font.pixelSize: Math.max(13, Math.round(root.placeholderPixelSize * 0.5))
                font.weight: Font.Medium
                font.letterSpacing: 1.0
                color: root.placeholderTextColor
            }
        }
    }

    Image {
        id: img
        anchors.fill: parent
        source: root.source
        sourceSize.width: root.sourceWidth
        sourceSize.height: root.sourceHeight
        asynchronous: true
        cache: root.cacheImage
        fillMode: root.fillMode
        visible: !root.useMultiEffect
        opacity: root.fadeIn ? (status === Image.Ready ? 1.0 : 0.0) : 1.0
        Behavior on opacity {
            enabled: root.fadeIn
            NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
        }
    }

    Rectangle {
        id: mask
        anchors.fill: parent
        radius: root.radius
        color: "#ffffff"
        visible: false
        layer.enabled: root.useMultiEffect
        layer.smooth: true
    }

    MultiEffect {
        anchors.fill: parent
        visible: root.useMultiEffect && (!root.fadeIn || img.status === Image.Ready)
        source: root.useMultiEffect ? img : null
        maskEnabled: true
        maskSource: root.useMultiEffect ? mask : null
        maskThresholdMin: 0.48
        maskSpreadAtMin: 0.06
        opacity: root.fadeIn ? (img.status === Image.Ready ? 1.0 : 0.0) : 1.0
        Behavior on opacity {
            enabled: root.fadeIn
            NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: root.rimWidth > 0 && root.rimColor.a > 0.001
        color: "transparent"
        border.width: root.rimWidth
        border.color: root.rimColor
    }
}
