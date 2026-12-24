import QtQuick
import QtQuick.Shapes

Item {
    id: icon
    property string name: "home"
    property color color: theme.foreground
    property real strokeWidth: 1.85
    property bool filled: false

    implicitWidth: 18
    implicitHeight: 18

    function pathData(n) {
        switch (n) {
        case "home":
            return "M3 10.5L12 3l9 7.5V20a1 1 0 0 1-1 1h-5.5v-6.5h-5V21H4a1 1 0 0 1-1-1z"
        case "search":
            return "M11 4a7 7 0 1 0 0 14 7 7 0 0 0 0-14zm5.1 12.1L20.5 20.5"
        case "library":
            return "M4 5.5A1.5 1.5 0 0 1 5.5 4H10a2 2 0 0 1 2 2v14a1.5 1.5 0 0 0-1.5-1.5H5.5A1.5 1.5 0 0 1 4 17z M20 5.5A1.5 1.5 0 0 0 18.5 4H14a2 2 0 0 0-2 2v14a1.5 1.5 0 0 1 1.5-1.5h5A1.5 1.5 0 0 0 20 17z"
        case "downloads":
            return "M12 4v11m0 0l-4.5-4.5M12 15l4.5-4.5M5 19.5h14"
        case "settings":
            return "M12 8.75a3.25 3.25 0 1 0 0 6.5 3.25 3.25 0 0 0 0-6.5z M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09a1.65 1.65 0 0 0-1-1.51 1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09a1.65 1.65 0 0 0 1.51-1 1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33h.01a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82v.01a1.65 1.65 0 0 0 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z"
        case "play":
            return "M7 5.2v13.6L19 12z"
        case "pause":
            return "M7.5 5h3v14h-3z M13.5 5h3v14h-3z"
        case "stop":
            return "M6 6h12v12H6z"
        case "back":
            return "M19 12H5m0 0l6.5-6.5M5 12l6.5 6.5"
        case "chevronLeft":
            return "M14.5 5.5L8 12l6.5 6.5"
        case "chevronRight":
            return "M9.5 5.5L16 12l-6.5 6.5"
        case "close":
            return "M6 6l12 12M18 6L6 18"
        case "bookmark":
            return "M6 4 L18 4 L18 20 L12 16 L6 20 Z"
        case "star":
            return "M12 3.5l2.6 5.3 5.9.85-4.25 4.15 1 5.85L12 16.9l-5.25 2.75 1-5.85L3.5 9.65l5.9-.85z"
        case "check":
            return "M5 12.5l4.5 4.5L19 7.5"
        case "refresh":
            return "M20 12a8 8 0 1 1-2.34-5.66L20 8.5 M20 4v4.5h-4.5"
        case "copy":
            return "M9 9h10v11H9z M5 15H4V4h11v1"
        case "trash":
            return "M4 7h16 M9 7V4h6v3 M7 7l1 13h8l1-13 M10.5 11v5 M13.5 11v5"
        case "expand":
            return "M14 4h6v6 M10 20H4v-6 M20 4l-6.5 6.5 M4 20l6.5-6.5"
        case "keyboard":
            return "M3 6.5h18v11H3z M6.5 10h1 M10 10h1 M13.5 10h1 M17 10h1 M7 14h10"
        case "external":
            return "M14 4h6v6 M20 4L11 13 M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5"
        case "clock":
            return "M12 3.5a8.5 8.5 0 1 0 0 17 8.5 8.5 0 0 0 0-17z M12 7.5V12l3 2"
        case "film":
            return "M4 5h16v14H4z M8 5v14 M16 5v14 M4 9.5h4 M16 9.5h4 M4 14.5h4 M16 14.5h4"
        case "alert":
            return "M12 3.8l9 15.7H3z M12 9.5v4.5 M12 16.8v.2"
        case "sort":
            return "M7 5v14m0 0l-3.5-3.5M7 19l3.5-3.5 M17 19V5m0 0l-3.5 3.5M17 5l3.5 3.5"
        case "shield":
            return "M12 3l7.5 3v6c0 4.6-3.1 8-7.5 9-4.4-1-7.5-4.4-7.5-9V6z M9 12l2 2 4-4"
        case "volume":
            return "M11 5L6 9H3v6h3l5 4V5z M15.5 8.5a5 5 0 0 1 0 7 M18.5 6a8.5 8.5 0 0 1 0 12"
        case "volumeMute":
            return "M11 5L6 9H3v6h3l5 4V5z M16 9l5 6 M21 9l-5 6"
        case "captions":
            return "M3 5h18v14H3z M7 11h4 M13 11h4 M7 14h2 M11 14h6"
        case "waveform":
            return "M4 10v4 M8 7v10 M12 4v16 M16 7v10 M20 10v4"
        case "shrink":
            return "M4 14h6v6 M20 10h-6V4 M14 10l6-6 M4 20l6-6"
        case "info":
            return "M12 3.5a8.5 8.5 0 1 0 0 17 8.5 8.5 0 0 0 0-17z M12 11v5 M12 8v.2"
        default:
            return "M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16z"
        }
    }

    Shape {
        width: 24
        height: 24
        anchors.centerIn: parent
        preferredRendererType: Shape.CurveRenderer
        scale: Math.min(icon.width, icon.height) / 24.0
        transformOrigin: Item.Center

        ShapePath {
            fillColor: icon.filled ? icon.color : "transparent"
            strokeColor: icon.color
            strokeWidth: icon.strokeWidth
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: icon.pathData(icon.name)
            }
        }
    }
}
