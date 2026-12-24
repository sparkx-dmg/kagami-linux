import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Floating Bento OS Canvas navigation chrome:
// - Desktop wide: Minimal top command header with brand mark (left), centered
//   Spotlight quick-launcher capsule (center), and compact Liquid Glass widget
//   action pill (right: Home, Library, Downloads, Shortcuts, Settings).
// - Compact narrow: Floating iOS 26/27 centered bottom liquid-glass pill dock.
Item {
    id: rail
    property bool wide: true
    property int currentPage: 0
    property int libraryCount: 0
    property int activeDownloadsCount: 0
    property bool scrolled: false
    property bool glassEffects: true
    property bool isLight: theme.light
    property color chromeColor: theme.background
    property color hoverColor: theme.colors.selection
    property color accentColor: theme.accent
    property color accentFgColor: theme.accentForeground
    property color fgColor: theme.foreground
    property color borderColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)
    property color subtleColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.68)
    property color highlightColor: "#ffffff"
    property int effRadius: 12
    property Item backdropItem: null
    property bool hideLauncherDuringMorph: false
    readonly property alias searchTriggerItem: launcherPill

    signal navigate(int targetPage)
    signal navigateFrom(int targetPage, Item sourceItem)
    signal showShortcuts()

    function emitNav(targetPage, sourceItem) {
        rail.navigateFrom(targetPage, sourceItem)
        rail.navigate(targetPage)
    }

    readonly property var navItems: [
        { id: "navHome", target: 0, label: qsTr("Home"), icon: "home", accentBadge: false },
        { id: "navSearch", target: 1, label: qsTr("Search"), icon: "search", accentBadge: false },
        { id: "navLibrary", target: 4, label: qsTr("Library"), icon: "library", accentBadge: false },
        { id: "navDownloads", target: 3, label: qsTr("Downloads"), icon: "downloads", accentBadge: true },
        { id: "navSettings", target: 6, label: qsTr("Settings"), icon: "settings", accentBadge: false }
    ]

    function badgeCount(target) {
        if (target === 4) return rail.libraryCount
        if (target === 3) return rail.activeDownloadsCount
        return 0
    }

    function activeBotIndex() {
        for (let i = 0; i < rail.navItems.length; ++i) {
            if (rail.navItems[i].target === rail.currentPage)
                return i
        }
        return -1
    }

    readonly property int botActiveIdx: rail.activeBotIndex()
    property int pressedBotTarget: -1
    property int pressedClusterTarget: -1

    readonly property real dockInset: 4
    readonly property real clusterInset: 4

    readonly property color activePillFill: rail.isLight
        ? "#ffffff"
        : Qt.rgba(1, 1, 1, 0.16)
    readonly property color activePillRim: rail.isLight
        ? Qt.rgba(0, 0, 0, 0.08)
        : Qt.rgba(1, 1, 1, 0.24)
    readonly property color hoverFill: rail.isLight
        ? Qt.rgba(0, 0, 0, 0.05)
        : Qt.rgba(1, 1, 1, 0.08)

    // Top widget-pill cluster descriptor (static so count updates never recreate delegates)
    readonly property var clusterItems: [
        { id: "navHome", target: 0, label: qsTr("Home"), icon: "home", badge: false },
        { id: "navLibrary", target: 4, label: qsTr("Library"), icon: "library", badge: true },
        { id: "navDownloads", target: 3, label: qsTr("Downloads"), icon: "downloads", dot: true }
    ]

    property int clusterRev: 0

    readonly property Item activeClusterItem: {
        void(rail.clusterRev)
        if (rail.currentPage === 0) return clusterRepeater.itemAt(0)
        if (rail.currentPage === 4) return clusterRepeater.itemAt(1)
        if (rail.currentPage === 3) return clusterRepeater.itemAt(2)
        if (rail.currentPage === 6) return clusterSettings
        return null
    }

    // Shared iOS 26/27 liquid-jelly active capsule (zero FBOs, zero ShaderEffects)
    component LiquidActivePill: Item {
        id: pill
        property real targetX: 0
        property real targetWidth: 0
        property real targetHeight: 36
        property real trackWidth: 0
        property real cornerRadius: 18
        property int activeKey: -1
        property bool active: false
        property bool pressed: false
        property bool isLight: false
        property bool glassEnabled: true
        property color fillColor: isLight ? "#ffffff" : Qt.rgba(1, 1, 1, 0.16)
        property color rimColor: isLight ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(1, 1, 1, 0.24)

        property real edgeLeft: 0
        property real edgeRight: 0
        property bool movingRight: true
        property bool initialized: false
        property bool suppressSpring: false
        property real flare: 0.0
        property real pressAmount: pressed ? 1.0 : 0.0

        property real _lastTrackWidth: -1
        property int _lastKey: -1
        property bool _wasActive: false

        function snapToTarget() {
            pill.suppressSpring = true
            pill.edgeLeft = pill.targetX
            pill.edgeRight = pill.targetX + pill.targetWidth
            pill._lastTrackWidth = pill.trackWidth
            pill._lastKey = pill.activeKey
            pill._wasActive = pill.active
            pill.initialized = pill.active && pill.targetWidth > 1
            Qt.callLater(function() { pill.suppressSpring = false })
        }

        function syncTarget() {
            if (!pill.active || pill.targetWidth <= 1 || pill.trackWidth <= 1) {
                pill._wasActive = false
                return
            }
            const trackChanged = Math.abs(pill.trackWidth - pill._lastTrackWidth) > 0.5
            if (!pill.initialized || !pill._wasActive || trackChanged) {
                const reappear = pill.initialized && !pill._wasActive && !trackChanged
                pill.snapToTarget()
                if (reappear)
                    flareAnim.restart()
                return
            }
            if (pill.activeKey !== pill._lastKey) {
                const oldCenter = (pill.edgeLeft + pill.edgeRight) * 0.5
                const newCenter = pill.targetX + pill.targetWidth * 0.5
                pill.movingRight = newCenter >= oldCenter
                pill._lastKey = pill.activeKey
                pill.suppressSpring = false
                pill.edgeLeft = pill.targetX
                pill.edgeRight = pill.targetX + pill.targetWidth
                flareAnim.restart()
            } else if (!pill.suppressSpring) {
                // Keep synced if active item width changed without a tab switch (e.g. badge digits)
                pill.edgeLeft = pill.targetX
                pill.edgeRight = pill.targetX + pill.targetWidth
            }
        }

        Component.onCompleted: syncTarget()
        onTargetXChanged: syncTarget()
        onTargetWidthChanged: syncTarget()
        onTrackWidthChanged: syncTarget()
        onActiveChanged: syncTarget()
        onActiveKeyChanged: syncTarget()

        // Tactile liquid bulge + spring rebound on press
        Behavior on pressAmount {
            SpringAnimation { spring: 6.4; damping: 0.34; mass: 0.54; epsilon: 0.005 }
        }

        // Asymmetric leading/trailing Apple fluid springs (silky droplet stretch & settle)
        Behavior on edgeLeft {
            enabled: !pill.suppressSpring && pill.initialized && pill.active
            SpringAnimation {
                spring: pill.movingRight ? 3.1 : 4.8
                damping: pill.movingRight ? 0.32 : 0.40
                mass: pill.movingRight ? 0.80 : 0.68
                epsilon: 0.12
            }
        }
        Behavior on edgeRight {
            enabled: !pill.suppressSpring && pill.initialized && pill.active
            SpringAnimation {
                spring: pill.movingRight ? 4.8 : 3.1
                damping: pill.movingRight ? 0.40 : 0.32
                mass: pill.movingRight ? 0.68 : 0.80
                epsilon: 0.12
            }
        }

        SequentialAnimation {
            id: flareAnim
            NumberAnimation { target: pill; property: "flare"; to: 1.0; duration: 95; easing.type: Easing.OutCubic }
            NumberAnimation { target: pill; property: "flare"; to: 0.0; duration: 360; easing.type: Easing.OutQuint }
        }

        // Allow subtle ~1.5px liquid overshoot without poking past outer glass curve
        readonly property real visLeft: Math.max(-1.5, Math.min(Math.max(0, pill.trackWidth - 16), pill.edgeLeft))
        readonly property real visRight: Math.max(pill.visLeft + 16, Math.min(pill.trackWidth + 1.5, pill.edgeRight))
        readonly property real visWidth: Math.max(0, pill.visRight - pill.visLeft)

        // Volume-preserving jelly squish while stretched mid-glide
        readonly property real stretchRatio: pill.targetWidth > 1
            ? Math.max(1.0, Math.min(1.65, pill.visWidth / pill.targetWidth))
            : 1.0
        readonly property real jellyScaleY: 1.0 / Math.pow(pill.stretchRatio, 0.30)

        // Subtle lift bloom + press bulge (driven via geometry so capsule radius stays razor crisp)
        readonly property real liftScaleX: 1.0 + 0.025 * pill.flare + 0.045 * pill.pressAmount
        readonly property real liftScaleY: (1.0 + 0.035 * pill.flare + 0.055 * pill.pressAmount) * pill.jellyScaleY

        readonly property real bodyW: pill.visWidth * pill.liftScaleX
        readonly property real bodyH: Math.max(0, pill.targetHeight * pill.liftScaleY)
        readonly property real bodyR: Math.max(0, Math.min(pill.cornerRadius, Math.min(pill.bodyW, pill.bodyH) * 0.5))

        x: (pill.visLeft + pill.visRight - pill.bodyW) * 0.5
        y: (pill.targetHeight - pill.bodyH) * 0.5
        width: pill.bodyW
        height: pill.bodyH
        opacity: pill.active && pill.visWidth > 1 ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

        // Subtle Apple ambient contact shadow beneath lifted glass pill (flat, never chunky 3D)
        Rectangle {
            visible: pill.glassEnabled && pill.height > 4
            x: 1
            y: 1 + 0.5 * pill.flare
            width: Math.max(0, parent.width - 2)
            height: Math.max(0, parent.height - 1)
            radius: pill.bodyR
            color: pill.isLight
                ? Qt.rgba(0, 0, 0, 0.038 + 0.024 * pill.flare + 0.015 * pill.pressAmount)
                : Qt.rgba(0, 0, 0, 0.14 + 0.05 * pill.flare)
        }

        // Flat, crystal-clear Apple iOS 26 liquid capsule (turns clearer & refracts slightly while gliding)
        Rectangle {
            id: pillBody
            anchors.fill: parent
            radius: pill.bodyR
            color: Qt.rgba(
                pill.fillColor.r,
                pill.fillColor.g,
                pill.fillColor.b,
                Math.max(0.06, pill.fillColor.a * (1.0 - 0.34 * pill.flare - 0.12 * Math.max(0, pill.pressAmount))))
            border.width: 1
            border.color: pill.isLight
                ? Qt.rgba(0, 0, 0, 0.055 + 0.04 * pill.flare)
                : Qt.rgba(1, 1, 1, 0.11 + 0.16 * pill.flare + 0.08 * Math.max(0, pill.pressAmount))
            clip: true
            Behavior on color { ColorAnimation { duration: 180; easing.type: Easing.OutCubic } }

            // Subtle traveling fluid light glint biased toward leading edge (only while gliding/pressed)
            Rectangle {
                visible: pill.glassEnabled && (pill.flare > 0.01 || pill.pressAmount > 0.01)
                width: Math.max(24, parent.width * 0.62)
                height: parent.height
                x: parent.width * (pill.movingRight ? 0.66 : 0.34) - width * 0.5
                opacity: Math.min(1.0, 0.45 * pill.flare + 0.24 * Math.max(0, pill.pressAmount))
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop {
                        position: 0.5
                        color: Qt.rgba(1, 1, 1, pill.isLight ? 0.38 : 0.16)
                    }
                    GradientStop { position: 1.0; color: "transparent" }
                }
            }
        }
    }

    // =========================================================================
    // DESKTOP WIDE: Floating Bento OS Top Command Header
    // =========================================================================
    Item {
        visible: rail.wide
        anchors.fill: parent

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 28
            anchors.rightMargin: 28
            anchors.topMargin: 12
            anchors.bottomMargin: 8
            spacing: 16

            // Left: Quiet brand mark + wordmark (click -> Home)
            Item {
                id: brandBtn
                Layout.preferredHeight: 42
                Layout.preferredWidth: brandRow.implicitWidth + 8
                scale: brandMouse.pressed ? 0.96 : 1.0
                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutQuint } }

                RowLayout {
                    id: brandRow
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 9

                    Image {
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        source: "qrc:/kagami.svg"
                        sourceSize.width: 52
                        sourceSize.height: 52
                        asynchronous: true
                        smooth: true
                    }

                    Label {
                        text: qsTr("Kagami")
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        font.letterSpacing: -0.4
                        color: rail.fgColor
                    }
                }

                MouseArea {
                    id: brandMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rail.emitNav(0, brandBtn)
                }
            }

            Item { Layout.fillWidth: true }

            // Center: Tactile Raycast / Spotlight Quick-Launcher Capsule (objectName: navSearch)
            GlassSurface {
                id: launcherPill
                objectName: "navSearch"
                Layout.preferredHeight: 42
                Layout.preferredWidth: Math.min(420, Math.max(240, rail.width * 0.34))
                radius: 21
                glassEnabled: rail.glassEffects
                isLight: rail.isLight
                surfaceColor: launchMouse.containsMouse ? rail.hoverColor : rail.chromeColor
                borderColor: rail.currentPage === 1
                    ? (rail.isLight ? Qt.rgba(0, 0, 0, 0.16) : Qt.rgba(1, 1, 1, 0.30))
                    : rail.borderColor
                highlightColor: rail.highlightColor
                backdropItem: rail.backdropItem
                elevated: true
                interactive: true
                topRimOpacity: rail.isLight ? 0.94 : 0.42
                fillOpacity: rail.glassEffects
                    ? (rail.isLight ? (rail.scrolled ? 0.88 : 0.78) : (rail.scrolled ? 0.82 : 0.68))
                    : 1.0
                opacity: (rail.currentPage === 1 || rail.hideLauncherDuringMorph) ? 0.0 : 1.0
                enabled: rail.currentPage !== 1 && !rail.hideLauncherDuringMorph
                Behavior on opacity { NumberAnimation { duration: rail.hideLauncherDuringMorph ? 0 : 160; easing.type: Easing.OutCubic } }
                scale: launchMouse.pressed ? 0.985 : 1.0
                Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuint } }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 10
                    spacing: 9

                    AppIcon {
                        name: "search"
                        Layout.preferredWidth: 15
                        Layout.preferredHeight: 15
                        strokeWidth: rail.currentPage === 1 ? 2.1 : 1.75
                        color: rail.currentPage === 1 ? rail.fgColor : rail.subtleColor
                    }

                    Label {
                        Layout.fillWidth: true
                        text: backend.query.length > 0 ? backend.query : qsTr("Search anime…")
                        font.pixelSize: 13
                        font.weight: backend.query.length > 0 ? Font.Medium : Font.Normal
                        color: backend.query.length > 0 ? rail.fgColor : rail.subtleColor
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                    }

                    Rectangle {
                        radius: 6
                        implicitWidth: 22
                        implicitHeight: 22
                        color: rail.isLight ? Qt.rgba(0, 0, 0, 0.055) : Qt.rgba(1, 1, 1, 0.08)
                        border.width: 1
                        border.color: rail.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.12)

                        Label {
                            anchors.centerIn: parent
                            text: "/"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: rail.subtleColor
                        }
                    }
                }

                MouseArea {
                    id: launchMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rail.emitNav(1, launcherPill)
                }
            }

            Item { Layout.fillWidth: true }

            // Right: Compact Floating Control-Center Widget Pill Cluster
            GlassSurface {
                id: clusterGlass
                Layout.preferredHeight: 44
                Layout.preferredWidth: clusterRow.implicitWidth + rail.clusterInset * 2
                radius: 22
                glassEnabled: rail.glassEffects
                isLight: rail.isLight
                surfaceColor: rail.chromeColor
                borderColor: rail.borderColor
                highlightColor: rail.highlightColor
                backdropItem: rail.backdropItem
                elevated: true
                interactive: true
                topRimOpacity: rail.isLight ? 0.94 : 0.42
                fillOpacity: rail.glassEffects
                    ? (rail.isLight ? (rail.scrolled ? 0.88 : 0.78) : (rail.scrolled ? 0.82 : 0.68))
                    : 1.0

                Item {
                    id: clusterTrack
                    anchors.fill: parent
                    anchors.margins: rail.clusterInset

                    LiquidActivePill {
                        id: clusterActivePill
                        z: 0
                        active: rail.activeClusterItem !== null
                        activeKey: rail.currentPage
                        targetX: rail.activeClusterItem ? rail.activeClusterItem.x : 0
                        targetWidth: rail.activeClusterItem ? rail.activeClusterItem.width : 0
                        targetHeight: clusterTrack.height
                        trackWidth: clusterTrack.width
                        cornerRadius: Math.max(0, clusterGlass.radius - rail.clusterInset)
                        pressed: rail.pressedClusterTarget === rail.currentPage
                        isLight: rail.isLight
                        glassEnabled: rail.glassEffects
                        fillColor: rail.activePillFill
                        rimColor: rail.activePillRim
                    }

                    RowLayout {
                        id: clusterRow
                        anchors.fill: parent
                        spacing: 2
                        z: 1

                        Repeater {
                            id: clusterRepeater
                            model: rail.clusterItems
                            onItemAdded: rail.clusterRev++
                            onItemRemoved: rail.clusterRev++
                            delegate: Rectangle {
                                id: cBtn
                                required property var modelData
                                readonly property bool isActive: rail.currentPage === modelData.target
                                readonly property int countVal: modelData.badge ? rail.libraryCount : 0
                                objectName: modelData.id
                                Layout.preferredWidth: modelData.badge && countVal > 0
                                    ? (countVal > 99 ? 58 : (countVal > 9 ? 54 : 48))
                                    : 38
                                Layout.preferredHeight: 36
                                radius: 18
                                color: !isActive && cMouse.containsMouse ? rail.hoverFill : "transparent"
                                scale: cMouse.pressed ? 0.90 : 1.0
                                Behavior on color { ColorAnimation { duration: 110 } }
                                Behavior on scale { SpringAnimation { spring: 6.0; damping: 0.36; mass: 0.55 } }

                                RowLayout {
                                    anchors.centerIn: parent
                                    spacing: 4

                                    AppIcon {
                                        name: cBtn.modelData.icon
                                        Layout.preferredWidth: 16
                                        Layout.preferredHeight: 16
                                        strokeWidth: cBtn.isActive ? 2.15 : 1.7
                                        color: cBtn.isActive || cMouse.containsMouse ? rail.fgColor : rail.subtleColor
                                    }

                                    Label {
                                        visible: cBtn.modelData.badge === true && cBtn.countVal > 0
                                        text: cBtn.countVal > 99 ? "99+" : String(cBtn.countVal)
                                        font.pixelSize: 10
                                        font.weight: Font.Bold
                                        color: cBtn.isActive ? rail.fgColor : rail.subtleColor
                                    }
                                }

                                Rectangle {
                                    visible: cBtn.modelData.dot === true && rail.activeDownloadsCount > 0
                                    anchors.top: parent.top
                                    anchors.right: parent.right
                                    anchors.topMargin: 5
                                    anchors.rightMargin: 6
                                    width: 7
                                    height: 7
                                    radius: 3.5
                                    color: rail.accentColor
                                }

                                ToolTip.visible: cMouse.containsMouse
                                ToolTip.delay: 360
                                ToolTip.text: cBtn.modelData.label

                                MouseArea {
                                    id: cMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onPressedChanged: {
                                        if (pressed)
                                            rail.pressedClusterTarget = cBtn.modelData.target
                                        else if (rail.pressedClusterTarget === cBtn.modelData.target)
                                            rail.pressedClusterTarget = -1
                                    }
                                    onClicked: rail.emitNav(cBtn.modelData.target, cBtn)
                                }
                            }
                        }

                        // Thin divider inside pill cluster
                        Rectangle {
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 16
                            Layout.leftMargin: 2
                            Layout.rightMargin: 2
                            color: rail.isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.12)
                        }

                        // Shortcuts ?
                        Rectangle {
                            Layout.preferredWidth: 38
                            Layout.preferredHeight: 36
                            radius: 18
                            color: scMouse.containsMouse ? rail.hoverFill : "transparent"
                            scale: scMouse.pressed ? 0.90 : 1.0
                            Behavior on color { ColorAnimation { duration: 110 } }
                            Behavior on scale { SpringAnimation { spring: 6.0; damping: 0.36; mass: 0.55 } }

                            AppIcon {
                                anchors.centerIn: parent
                                name: "keyboard"
                                width: 15
                                height: 15
                                strokeWidth: 1.7
                                color: scMouse.containsMouse ? rail.fgColor : rail.subtleColor
                            }

                            ToolTip.visible: scMouse.containsMouse
                            ToolTip.delay: 360
                            ToolTip.text: qsTr("Shortcuts")

                            MouseArea {
                                id: scMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: rail.showShortcuts()
                            }
                        }

                        // Settings
                        Rectangle {
                            id: clusterSettings
                            objectName: "navSettings"
                            readonly property bool isActive: rail.currentPage === 6
                            Layout.preferredWidth: 38
                            Layout.preferredHeight: 36
                            radius: 18
                            color: !isActive && csMouse.containsMouse ? rail.hoverFill : "transparent"
                            scale: csMouse.pressed ? 0.90 : 1.0
                            Behavior on color { ColorAnimation { duration: 110 } }
                            Behavior on scale { SpringAnimation { spring: 6.0; damping: 0.36; mass: 0.55 } }

                            AppIcon {
                                anchors.centerIn: parent
                                name: "settings"
                                width: 16
                                height: 16
                                strokeWidth: clusterSettings.isActive ? 2.15 : 1.7
                                color: clusterSettings.isActive || csMouse.containsMouse ? rail.fgColor : rail.subtleColor
                            }

                            ToolTip.visible: csMouse.containsMouse
                            ToolTip.delay: 360
                            ToolTip.text: qsTr("Settings")

                            MouseArea {
                                id: csMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onPressedChanged: {
                                    if (pressed)
                                        rail.pressedClusterTarget = 6
                                    else if (rail.pressedClusterTarget === 6)
                                        rail.pressedClusterTarget = -1
                                }
                                onClicked: rail.emitNav(6, clusterSettings)
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // COMPACT NARROW: Floating iOS 26/27 Bottom Liquid Glass Pill Dock
    // =========================================================================
    GlassSurface {
        id: dockGlass
        visible: !rail.wide
        readonly property real dockHeight: Math.min(56, Math.max(0, parent.height - 12))
        x: Math.round((parent.width - width) * 0.5)
        y: Math.max(0, Math.round((parent.height - dockHeight) * 0.5) - 1)
        width: Math.min(Math.max(0, parent.width - 24), 460)
        height: dockHeight
        radius: dockHeight * 0.5
        glassEnabled: rail.glassEffects
        isLight: rail.isLight
        surfaceColor: rail.chromeColor
        borderColor: rail.borderColor
        highlightColor: rail.highlightColor
        backdropItem: rail.backdropItem
        elevated: true
        topRimOpacity: rail.isLight ? 0.94 : 0.42
        fillOpacity: rail.glassEffects
            ? (rail.isLight ? 0.78 : 0.68)
            : 1.0
        sheenStrength: 1.0

        // Single symmetric inset track so active pill and all 5 slots share identical geometry
        Item {
            id: botTrack
            anchors.fill: parent
            anchors.margins: rail.dockInset
            readonly property int tabCount: rail.navItems.length
            readonly property real slotWidth: tabCount > 0 ? width / tabCount : 0

            LiquidActivePill {
                id: botActivePill
                z: 0
                active: rail.botActiveIdx >= 0
                activeKey: rail.botActiveIdx
                targetX: rail.botActiveIdx >= 0 ? rail.botActiveIdx * botTrack.slotWidth : 0
                targetWidth: rail.botActiveIdx >= 0 ? botTrack.slotWidth : 0
                targetHeight: botTrack.height
                trackWidth: botTrack.width
                cornerRadius: Math.max(0, dockGlass.radius - rail.dockInset)
                pressed: rail.pressedBotTarget === rail.currentPage
                isLight: rail.isLight
                glassEnabled: rail.glassEffects
                fillColor: rail.activePillFill
                rimColor: rail.activePillRim
            }

            Repeater {
                id: botRepeater
                model: rail.navItems
                delegate: Item {
                    id: botItem
                    required property int index
                    required property var modelData
                    readonly property bool isActive: rail.currentPage === modelData.target
                    readonly property int badgeValue: rail.badgeCount(modelData.target)
                    objectName: rail.wide ? "" : modelData.id + "Compact"
                    x: index * botTrack.slotWidth
                    y: 0
                    width: botTrack.slotWidth
                    height: botTrack.height
                    z: 1

                    Column {
                        anchors.centerIn: parent
                        width: Math.max(0, botItem.width - 4)
                        spacing: 2
                        scale: botMouse.pressed ? 0.90 : 1.0
                        transformOrigin: Item.Center
                        Behavior on scale { SpringAnimation { spring: 6.0; damping: 0.36; mass: 0.55 } }

                        Item {
                            width: 22
                            height: 19
                            anchors.horizontalCenter: parent.horizontalCenter

                            AppIcon {
                                id: tabIcon
                                anchors.centerIn: parent
                                name: botItem.modelData.icon
                                width: 17
                                height: 17
                                strokeWidth: botItem.isActive ? 2.1 : 1.65
                                color: botItem.isActive ? rail.fgColor : rail.subtleColor
                                Behavior on color { ColorAnimation { duration: 130 } }
                            }

                            Rectangle {
                                visible: botItem.badgeValue > 0
                                anchors.left: tabIcon.right
                                anchors.leftMargin: -3
                                anchors.top: tabIcon.top
                                anchors.topMargin: -4
                                height: 14
                                width: Math.max(14, bBadge.implicitWidth + 6)
                                radius: 7
                                color: botItem.modelData.accentBadge
                                    ? rail.accentColor
                                    : (rail.isLight ? Qt.rgba(0.12, 0.12, 0.14, 0.14) : Qt.rgba(1, 1, 1, 0.22))
                                border.width: 1
                                border.color: rail.isLight ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(0, 0, 0, 0.35)
                                z: 2

                                Label {
                                    id: bBadge
                                    anchors.centerIn: parent
                                    text: botItem.badgeValue > 99 ? "99+" : String(botItem.badgeValue)
                                    font.pixelSize: 9
                                    font.weight: Font.Bold
                                    color: botItem.modelData.accentBadge ? rail.accentFgColor : rail.fgColor
                                }
                            }
                        }

                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: botItem.modelData.label
                            font.pixelSize: 10
                            font.weight: botItem.isActive ? Font.DemiBold : Font.Normal
                            color: botItem.isActive ? rail.fgColor : rail.subtleColor
                            Behavior on color { ColorAnimation { duration: 130 } }
                        }
                    }

                    MouseArea {
                        id: botMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onPressedChanged: {
                            if (pressed)
                                rail.pressedBotTarget = botItem.modelData.target
                            else if (rail.pressedBotTarget === botItem.modelData.target)
                                rail.pressedBotTarget = -1
                        }
                        onClicked: rail.emitNav(botItem.modelData.target, botItem)
                    }
                }
            }
        }
    }
}
