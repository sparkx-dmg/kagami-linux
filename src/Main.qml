import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Window

ApplicationWindow {
    id: win
    width: 1180
    height: 780
    minimumWidth: 720
    minimumHeight: 520
    visible: true
    title: qsTr("Kagami")
    color: win.bgColor

    Material.theme: win.isLight ? Material.Light : Material.Dark
    Material.accent: win.accentColor
    Material.background: win.bgColor
    Material.foreground: win.fgColor

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool wideLayout: win.width >= 880

    // backend.uiTheme is already normalized (including legacy theme migrations).
    readonly property string uiThemeId: {
        const id = backend.uiTheme || "omarchy"
        return (id === "graphite" || id === "silver" || id === "porcelain" || id === "linen") ? id : "omarchy"
    }
    readonly property bool glassEffects: backend.glassEffects

    readonly property var paletteTable: ({
        graphite: {
            isLight: false,
            bg: "#070709",
            surface: "#18181b",
            chrome: "#111114",
            hover: "#26262a",
            fg: "#f8f8fa",
            subtle: Qt.rgba(245/255, 245/255, 247/255, 0.68),
            border: Qt.rgba(1, 1, 1, 0.14),
            accent: "#0a84ff",
            accentFg: "#ffffff",
            danger: "#ff453a",
            success: "#30d158",
            highlight: "#ffffff"
        },
        silver: {
            isLight: false,
            bg: "#09090b",
            surface: "#17171a",
            chrome: "#111113",
            hover: "#252529",
            fg: "#f8f8fa",
            subtle: Qt.rgba(245/255, 245/255, 247/255, 0.66),
            border: Qt.rgba(1, 1, 1, 0.14),
            accent: "#f2f2f7",
            accentFg: "#09090b",
            danger: "#ff453a",
            success: "#30d158",
            highlight: "#ffffff"
        },
        porcelain: {
            isLight: true,
            bg: "#f5f5f7",
            surface: "#ffffff",
            chrome: "#f2f2f5",
            hover: "#e6e6eb",
            fg: "#141416",
            subtle: Qt.rgba(20/255, 20/255, 22/255, 0.62),
            border: Qt.rgba(0, 0, 0, 0.09),
            accent: "#0071e3",
            accentFg: "#ffffff",
            danger: "#ff3b30",
            success: "#28cd41",
            highlight: "#ffffff"
        },
        linen: {
            isLight: true,
            bg: "#f7f4ef",
            surface: "#fffefa",
            chrome: "#f0ebe3",
            hover: "#e5ded3",
            fg: "#191714",
            subtle: Qt.rgba(25/255, 23/255, 20/255, 0.62),
            border: Qt.rgba(25/255, 23/255, 20/255, 0.10),
            accent: "#8c5a32",
            accentFg: "#ffffff",
            danger: "#c93b2b",
            success: "#2e7d32",
            highlight: "#ffffff"
        }
    })

    readonly property var activePalette: win.uiThemeId === "omarchy" ? null : win.paletteTable[win.uiThemeId]

    // Shared theme tokens passed to all pages, sheets, and chrome.
    readonly property bool isLight: win.activePalette ? win.activePalette.isLight : theme.light
    readonly property color bgColor: win.activePalette ? win.activePalette.bg : theme.background
    readonly property color fgColor: win.activePalette ? win.activePalette.fg : theme.foreground
    readonly property color accentColor: win.activePalette ? win.activePalette.accent : theme.accent
    readonly property color accentFgColor: win.activePalette ? win.activePalette.accentFg : theme.accentForeground
    readonly property color surfaceColor: win.activePalette
        ? win.activePalette.surface
        : (theme.colors.lighter_background !== undefined
            ? theme.colors.lighter_background
            : (theme.light
                ? "#ffffff"
                : Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.075))))
    readonly property color chromeColor: win.activePalette
        ? win.activePalette.chrome
        : (theme.colors.darker_background !== undefined
            ? theme.colors.darker_background
            : (theme.colors.dark_background !== undefined
                ? theme.colors.dark_background
                : (theme.light
                    ? Qt.tint(theme.background, Qt.rgba(0, 0, 0, 0.03))
                    : Qt.tint(theme.background, Qt.rgba(0, 0, 0, 0.24)))))
    readonly property color hoverColor: win.activePalette
        ? win.activePalette.hover
        : (theme.colors.selection !== undefined
            ? theme.colors.selection
            : Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, theme.light ? 0.07 : 0.10))
    readonly property color subtleColor: win.activePalette
        ? win.activePalette.subtle
        : Qt.rgba(win.fgColor.r, win.fgColor.g, win.fgColor.b, win.isLight ? 0.58 : 0.62)
    readonly property color borderColor: win.activePalette
        ? win.activePalette.border
        : (win.isLight ? Qt.rgba(0, 0, 0, 0.09) : Qt.rgba(1, 1, 1, 0.12))
    readonly property color highlightColor: "#ffffff"
    readonly property color dangerColor: win.activePalette
        ? win.activePalette.danger
        : (theme.colors.red !== undefined ? theme.colors.red : "#ff453a")
    readonly property color successColor: win.activePalette
        ? win.activePalette.success
        : (theme.colors.green !== undefined ? theme.colors.green : "#30d158")
    readonly property int effRadius: win.uiThemeId === "omarchy" ? Math.max(8, theme.radius) : 12

    // Gate MultiEffect / ShaderEffectSource FBOs strictly to GPU backends (OpenGL/Vulkan).
    readonly property bool gpuEffectsAvailable: root.GraphicsInfo.api !== GraphicsInfo.Software
        && root.GraphicsInfo.api !== GraphicsInfo.Unknown

    // Shared pre-blurred half-res backdrop exposed to GlassSurface panels (zero feedback cycles).
    readonly property Item sharedBackdrop: (win.glassEffects && win.gpuEffectsAvailable) ? sharedBackdropSource : null

    // Dynamic ambient artwork wash sourced from current Details or active Hero slide.
    property string activeHeroArtworkUrl: ""
    readonly property string liveArtworkUrl: {
        if (win.pageIndex === 2 && backend.currentAnime) {
            return backend.currentAnime.localBannerUrl || backend.currentAnime.localCoverUrl || ""
        }
        if (win.activeHeroArtworkUrl !== "")
            return win.activeHeroArtworkUrl
        if (win.heroItems && win.heroItems.length > 0 && win.heroItems[0]) {
            return win.heroItems[0].localBannerUrl || win.heroItems[0].localCoverUrl || ""
        }
        return ""
    }
    property bool ambientSlotA: true
    property string ambientArtA: ""
    property string ambientArtB: ""
    onLiveArtworkUrlChanged: {
        if (liveArtworkUrl === "")
            return
        const cur = ambientSlotA ? ambientArtA : ambientArtB
        if (liveArtworkUrl === cur)
            return
        if (ambientSlotA) {
            ambientArtB = liveArtworkUrl
            ambientSlotA = false
        } else {
            ambientArtA = liveArtworkUrl
            ambientSlotA = true
        }
    }

    Behavior on color { ColorAnimation { duration: 240; easing.type: Easing.OutCubic } }

    // Navigation stack: 0 Home, 1 Search, 2 Details, 3 Downloads, 4 Library, 5 Player, 6 Settings
    property var navStack: [0]
    property var forwardStack: []
    property int lastPageIndex: 0
    property int lastNavDepth: 1
    property bool transitionsReady: false
    readonly property int pageIndex: navStack.length > 0 ? navStack[navStack.length - 1] : 0
    property int libraryTab: 0
    property bool videoLoaded: false
    property bool playerFullscreen: false
    property bool controlsVisible: true

    // Compatibility proxies for tests inspecting window properties.
    readonly property int episodePageCount: detailsPage.episodePageCount
    readonly property var visibleEpisodes: detailsPage.visibleEpisodes

    readonly property int activeDownloadsCount: {
        const list = backend.downloads || []
        let n = 0
        for (let i = 0; i < list.length; ++i) {
            const st = list[i].state
            if (st === "downloading" || st === "fetching_metadata" || st === "queued")
                ++n
        }
        return n
    }

    readonly property var heroItems: {
        if (backend.trending && backend.trending.length > 0)
            return backend.trending
        if (backend.seasonal && backend.seasonal.length > 0)
            return backend.seasonal
        return []
    }

    readonly property bool typing: (win.pageIndex === 1 && searchPage.typing) || (releaseSheet.opened && releaseSheet.manualTyping)

    // Zero-stutter GPU-native dual-page transitions & origin-anchored morphs (no JS tick loops, no live FBO stalls!)
    property bool transitionRunning: false
    property bool searchMorphActive: false
    property real searchMorphTextOpacity: 0.0
    property string searchMorphText: ""
    property var pendingOriginRect: null
    property string pendingMorphKind: ""   // "", "search", "details", "origin"
    property var lastSearchOriginRect: null
    property var lastDetailsOriginRect: null
    property bool focusSearchAfterMorph: false

    readonly property var appleEaseCurve: [0.22, 0.0, 0.16, 1.0, 1.0, 1.0]
    readonly property var appleSpringOvershootCurve: [0.24, 0.0, 0.14, 1.03, 1.0, 1.0]
    readonly property var appleExitCurve: [0.32, 0.0, 0.67, 0.0, 1.0, 1.0]

    function captureOriginRect(item) {
        if (!item || !item.visible || item.width <= 1 || item.height <= 1)
            return null
        const pt = item.mapToItem(win.contentItem, 0, 0)
        if (!isFinite(pt.x) || !isFinite(pt.y))
            return null
        const w = item.width
        const h = item.height
        const r = (item.radius !== undefined && isFinite(item.radius))
            ? Math.max(0, Math.min(Math.min(w, h) * 0.5, item.radius))
            : (h <= 64 ? h * 0.5 : 16)
        return { x: pt.x, y: pt.y, w: w, h: h, r: r, winW: win.width, winH: win.height }
    }

    function rectMatchesWindow(rect) {
        return !!(rect && Math.abs(rect.winW - win.width) <= 4 && Math.abs(rect.winH - win.height) <= 4)
    }

    function targetSearchBarRect() {
        const bar = searchPage.searchBarItem
        if (bar && bar.width > 80 && bar.height > 20) {
            const pt = bar.mapToItem(win.contentItem, 0, 0)
            if (isFinite(pt.x) && isFinite(pt.y) && pt.y >= 0 && pt.y < win.height)
                return { x: pt.x, y: pt.y, w: bar.width, h: bar.height, r: bar.radius || 25 }
        }
        const pad = win.width >= 760 ? 32 : 18
        const topInset = win.wideLayout ? 66 : 0
        const w = Math.min(win.width - pad * 2, 640)
        return {
            x: (win.width - w) * 0.5,
            y: topInset > 0 ? (topInset + 22) : pad,
            w: w,
            h: 50,
            r: 25
        }
    }

    function tabOrder(idx) {
        switch (idx) {
        case 0: return 0 // Home
        case 1: return 1 // Search
        case 4: return 2 // Library
        case 3: return 3 // Downloads
        case 6: return 4 // Settings
        default: return 0
        }
    }

    function pageItem(idx) {
        switch (idx) {
        case 0: return homePage
        case 1: return searchPage
        case 2: return detailsPage
        case 3: return downloadsPage
        case 4: return libraryPage
        case 5: return playerPage
        case 6: return settingsPage
        default: return null
        }
    }

    function resetOtherPages(keepIdx) {
        for (let i = 0; i <= 6; ++i) {
            const it = win.pageItem(i)
            if (!it)
                continue
            if (i === keepIdx) {
                it.visible = true
                it.x = 0; it.y = 0; it.scale = 1.0; it.opacity = 1.0; it.z = 1
            } else {
                it.visible = false
                it.x = 0; it.y = 0; it.scale = 1.0; it.opacity = 1.0; it.z = 0
            }
        }
    }

    function finishNavTransition() {
        pageNavAnim.stop()
        searchMorphAnim.stop()
        win.transitionRunning = false
        win.searchMorphActive = false
        navBar.hideLauncherDuringMorph = false
        homePage.hideSearchTriggerDuringMorph = false
        searchMorphCapsule.visible = false
        searchMorphCapsule.opacity = 1.0
        win.searchMorphTextOpacity = 0.0
        searchPage.morphHideSearchBar = false
        searchPage.morphBarOpacity = 1.0
        searchPage.morphBodyOpacity = 1.0
        searchPage.morphBodyOffsetY = 0
        win.resetOtherPages(win.pageIndex)
        if (win.focusSearchAfterMorph) {
            win.focusSearchAfterMorph = false
            if (win.pageIndex === 1)
                Qt.callLater(function() { searchPage.focusInput() })
        }
    }

    ParallelAnimation {
        id: pageNavAnim
        onFinished: {
            if (!win.searchMorphActive)
                win.finishNavTransition()
        }

        NumberAnimation { id: inXAnim; property: "x"; to: 0; duration: 360; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
        NumberAnimation { id: inYAnim; property: "y"; to: 0; duration: 360; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
        NumberAnimation { id: inOpAnim; property: "opacity"; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
        NumberAnimation { id: inScAnim; property: "scale"; to: 1.0; duration: 380; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }

        NumberAnimation { id: outXAnim; property: "x"; duration: 320; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
        NumberAnimation { id: outYAnim; property: "y"; duration: 320; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
        NumberAnimation { id: outOpAnim; property: "opacity"; to: 0.0; duration: 240; easing.type: Easing.OutCubic }
        NumberAnimation { id: outScAnim; property: "scale"; to: 1.0; duration: 320; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
    }

    // Staggered Apple fluid Search capsule morph:
    // Width leads with gentle liquid overshoot, Y curves cleanly, placeholder text reveals
    // naturally inside the stretching bar, body floats up after a brief beat, and the final
    // 75ms crossfades invisibly into the real Spotlight bar (zero 1-frame snap!).
    ParallelAnimation {
        id: searchMorphAnim
        onFinished: {
            if (win.searchMorphActive)
                win.finishNavTransition()
        }

        NumberAnimation { id: smXAnim; target: searchMorphCapsule; property: "x"; duration: 380; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
        NumberAnimation { id: smYAnim; target: searchMorphCapsule; property: "y"; duration: 400; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
        NumberAnimation { id: smWAnim; target: searchMorphCapsule; property: "width"; duration: 420; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleSpringOvershootCurve }
        NumberAnimation { id: smHAnim; target: searchMorphCapsule; property: "height"; duration: 340; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
        NumberAnimation { id: smRAnim; target: searchMorphCapsule; property: "radius"; duration: 340; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }

        SequentialAnimation {
            PauseAnimation { id: smTextPause; duration: 90 }
            NumberAnimation { id: smTextOpAnim; target: win; property: "searchMorphTextOpacity"; duration: 190; easing.type: Easing.OutCubic }
        }

        SequentialAnimation {
            PauseAnimation { id: smBodyPause; duration: 85 }
            ParallelAnimation {
                NumberAnimation { id: smBodyOpAnim; target: searchPage; property: "morphBodyOpacity"; duration: 280; easing.type: Easing.OutCubic }
                NumberAnimation { id: smBodyYAnim; target: searchPage; property: "morphBodyOffsetY"; duration: 360; easing.type: Easing.BezierSpline; easing.bezierCurve: win.appleEaseCurve }
            }
        }

        SequentialAnimation {
            PauseAnimation { id: smHandoffPause; duration: 345 }
            ParallelAnimation {
                NumberAnimation { id: smCapFadeAnim; target: searchMorphCapsule; property: "opacity"; to: 0.0; duration: 75; easing.type: Easing.OutCubic }
                NumberAnimation { id: smRealBarFadeAnim; target: searchPage; property: "morphBarOpacity"; to: 1.0; duration: 75; easing.type: Easing.OutCubic }
            }
        }
    }

    onPageIndexChanged: {
        const prevPage = win.lastPageIndex
        const prevDepth = win.lastNavDepth
        const nextPage = win.pageIndex
        const nextDepth = win.navStack.length
        const originRect = win.pendingOriginRect
        const morphKind = win.pendingMorphKind
        win.pendingOriginRect = null
        win.pendingMorphKind = ""
        win.lastPageIndex = nextPage
        win.lastNavDepth = nextDepth

        if (nextPage !== 1 && searchPage.typing)
            searchPage.dropFocus()
        if (nextPage !== 5 && win.playerFullscreen)
            win.exitFullscreen()
        if (nextPage === 5)
            win.revealPlayerControls()

        if (!win.transitionsReady || nextPage === prevPage) {
            win.finishNavTransition()
            return
        }

        // Stop any in-flight animations cleanly before starting the new morph/transition.
        pageNavAnim.stop()
        searchMorphAnim.stop()
        win.searchMorphActive = false
        navBar.hideLauncherDuringMorph = false
        homePage.hideSearchTriggerDuringMorph = false
        searchMorphCapsule.visible = false
        win.searchMorphTextOpacity = 0.0
        searchPage.morphHideSearchBar = false
        searchPage.morphBarOpacity = 1.0
        searchPage.morphBodyOpacity = 1.0
        searchPage.morphBodyOffsetY = 0

        const inItem = win.pageItem(nextPage)
        const outItem = win.pageItem(prevPage)
        if (!inItem || !outItem) {
            win.finishNavTransition()
            return
        }

        // Hide all unrelated pages immediately so GPU only composites 2 items.
        for (let i = 0; i <= 6; ++i) {
            const it = win.pageItem(i)
            if (it && i !== nextPage && i !== prevPage) {
                it.visible = false
                it.x = 0; it.y = 0; it.scale = 1.0; it.opacity = 1.0; it.z = 0
            }
        }

        const dir = win.rightToLeft ? -1 : 1
        let inStartX = 0, inStartY = 0, inStartScale = 0.992
        let outEndX = 0, outEndY = 0, outEndScale = 1.0
        let inStartOp = 0.0, outEndOp = 0.0
        let dur = 220
        let useSearchMorph = false
        let smFrom = null, smTo = null
        let bodyOpFrom = 1.0, bodyOpTo = 1.0, bodyYFrom = 0, bodyYTo = 0

        let inOpDur = 200
        let outOpDur = 200
        let smExpanding = false

        if (nextPage === 1 && morphKind === "search" && originRect) {
            // Apple Liquid Glass Search expand: single continuous pill lifts from trigger into Spotlight bar.
            inItem.x = 0; inItem.y = 0; inItem.scale = 1.0
            smFrom = originRect
            smTo = win.targetSearchBarRect()
            useSearchMorph = true
            smExpanding = true
            inStartOp = 1.0
            inStartScale = 1.0
            outEndScale = 0.94
            outEndY = 16
            dur = 460
            inOpDur = 120
            outOpDur = 320
            bodyOpFrom = 0.0; bodyOpTo = 1.0
            bodyYFrom = 44; bodyYTo = 0
        } else if (prevPage === 1 && nextPage !== 1 && nextPage !== 2 && nextPage !== 5 && win.rectMatchesWindow(win.lastSearchOriginRect)) {
            // Reverse Search collapse back directly into its trigger (works for Home button, Escape, Backspace, and dock!).
            outItem.x = 0; outItem.y = 0; outItem.scale = 1.0
            smFrom = win.targetSearchBarRect()
            smTo = win.lastSearchOriginRect
            useSearchMorph = true
            smExpanding = false
            inStartOp = 0.0
            inStartScale = 0.94
            inStartY = 14
            outEndOp = 1.0
            outEndScale = 1.0
            dur = 420
            inOpDur = 340
            outOpDur = 240
            bodyOpFrom = 1.0; bodyOpTo = 0.0
            bodyYFrom = 0; bodyYTo = 32
        } else if (nextPage === 2 && originRect) {
            // App Store-style card zoom: DetailsPage flies out of clicked card while previous page recedes.
            const dx = (originRect.x + originRect.w * 0.5) - win.width * 0.5
            const dy = (originRect.y + originRect.h * 0.5) - win.height * 0.5
            inStartX = dx * 0.58
            inStartY = dy * 0.50
            inStartScale = 0.80
            outEndScale = 0.93
            outEndY = -10
            dur = 440
            inOpDur = 210
            outOpDur = 300
        } else if (prevPage === 2 && nextDepth < prevDepth && win.rectMatchesWindow(win.lastDetailsOriginRect)) {
            // Reverse card zoom back toward the clicked card.
            const r = win.lastDetailsOriginRect
            const dx = (r.x + r.w * 0.5) - win.width * 0.5
            const dy = (r.y + r.h * 0.5) - win.height * 0.5
            inStartScale = 0.93
            inStartY = -8
            outEndX = dx * 0.58
            outEndY = dy * 0.50
            outEndScale = 0.80
            dur = 380
            inOpDur = 260
            outOpDur = 260
        } else if (originRect && nextPage !== 5 && prevPage !== 5) {
            // Dynamic fluid zoom-glide for Genres bento tiles and NavRail buttons.
            const dx = (originRect.x + originRect.w * 0.5) - win.width * 0.5
            const dy = (originRect.y + originRect.h * 0.5) - win.height * 0.5
            inStartX = dx * 0.28
            inStartY = dy * 0.24
            inStartScale = 0.92
            outEndScale = 0.955
            dur = 380
            inOpDur = 230
            outOpDur = 260
        } else if (nextPage === 5 || prevPage === 5) {
            inStartScale = 0.94
            outEndScale = 0.96
            dur = 340
            inOpDur = 220
            outOpDur = 220
        } else if (nextDepth > prevDepth) {
            inStartX = 64 * dir
            outEndX = -32 * dir
            inStartScale = 0.98
            outEndScale = 0.965
            dur = 380
            inOpDur = 240
            outOpDur = 260
        } else if (nextDepth < prevDepth) {
            inStartX = -32 * dir
            outEndX = 64 * dir
            inStartScale = 0.965
            outEndScale = 0.98
            dur = 360
            inOpDur = 240
            outOpDur = 250
        } else {
            const tdir = win.tabOrder(nextPage) >= win.tabOrder(prevPage) ? 1 : -1
            inStartX = 38 * tdir * dir
            outEndX = -24 * tdir * dir
            inStartScale = 0.982
            outEndScale = 0.982
            dur = 340
            inOpDur = 220
            outOpDur = 220
        }

        win.transitionRunning = true
        win.searchMorphActive = useSearchMorph

        inItem.visible = true
        inItem.z = (prevPage === 1 && useSearchMorph) ? 1 : 2
        inItem.x = inStartX
        inItem.y = inStartY
        inItem.scale = inStartScale
        inItem.opacity = inStartOp

        outItem.visible = true
        outItem.z = (prevPage === 1 && useSearchMorph) ? 2 : 1
        outItem.x = 0
        outItem.y = 0
        outItem.scale = 1.0
        outItem.opacity = 1.0

        inXAnim.target = inItem; inXAnim.from = inStartX; inXAnim.to = 0; inXAnim.duration = dur
        inYAnim.target = inItem; inYAnim.from = inStartY; inYAnim.to = 0; inYAnim.duration = dur
        inOpAnim.target = inItem; inOpAnim.from = inStartOp; inOpAnim.to = 1.0; inOpAnim.duration = inOpDur
        inScAnim.target = inItem; inScAnim.from = inStartScale; inScAnim.to = 1.0; inScAnim.duration = dur

        outXAnim.target = outItem; outXAnim.from = 0; outXAnim.to = outEndX; outXAnim.duration = dur
        outYAnim.target = outItem; outYAnim.from = 0; outYAnim.to = outEndY; outYAnim.duration = dur
        outOpAnim.target = outItem; outOpAnim.from = 1.0; outOpAnim.to = outEndOp; outOpAnim.duration = outOpDur
        outScAnim.target = outItem; outScAnim.from = 1.0; outScAnim.to = outEndScale; outScAnim.duration = dur

        if (useSearchMorph && smFrom && smTo) {
            navBar.hideLauncherDuringMorph = win.wideLayout
            homePage.hideSearchTriggerDuringMorph = !win.wideLayout && (nextPage === 0 || prevPage === 0)
            searchPage.morphHideSearchBar = true
            searchPage.morphBarOpacity = 0.0
            searchPage.morphBodyOpacity = bodyOpFrom
            searchPage.morphBodyOffsetY = bodyYFrom
            win.searchMorphText = backend.query.length > 0 ? backend.query : qsTr("Search by English or Japanese title…")
            win.searchMorphTextOpacity = smExpanding ? 0.0 : 1.0

            searchMorphCapsule.x = smFrom.x
            searchMorphCapsule.y = smFrom.y
            searchMorphCapsule.width = smFrom.w
            searchMorphCapsule.height = smFrom.h
            searchMorphCapsule.radius = smFrom.r
            searchMorphCapsule.opacity = 1.0
            searchMorphCapsule.visible = true

            // Real optical liquid-refraction impulse + expanding light wave on launch & collapse
            const dvx = (smTo.x + smTo.w * 0.5) - (smFrom.x + smFrom.w * 0.5)
            const dvy = (smTo.y + smTo.h * 0.5) - (smFrom.y + smFrom.h * 0.5)
            searchMorphCapsule.triggerLiquidImpulse(dvx * 0.09, dvy * 0.09, smExpanding ? 1.15 : 0.85)
            searchMorphCapsule.triggerRipple(smExpanding ? 0.15 : 0.85, 0.5)

            if (smExpanding) {
                smXAnim.duration = 400
                smYAnim.duration = 410
                smWAnim.duration = 420; smWAnim.easing.bezierCurve = win.appleSpringOvershootCurve
                smHAnim.duration = 370
                smRAnim.duration = 360
                smTextPause.duration = 110
                smTextOpAnim.from = 0.0; smTextOpAnim.to = 1.0; smTextOpAnim.duration = 190
                smBodyPause.duration = 95
                smBodyOpAnim.from = bodyOpFrom; smBodyOpAnim.to = bodyOpTo; smBodyOpAnim.duration = 260
                smBodyYAnim.from = bodyYFrom; smBodyYAnim.to = bodyYTo; smBodyYAnim.duration = 320
                smHandoffPause.duration = 340
                smCapFadeAnim.duration = 80
                smRealBarFadeAnim.from = 0.0; smRealBarFadeAnim.to = 1.0; smRealBarFadeAnim.duration = 80
            } else {
                smXAnim.duration = 350
                smYAnim.duration = 340
                smWAnim.duration = 360; smWAnim.easing.bezierCurve = win.appleEaseCurve
                smHAnim.duration = 330
                smRAnim.duration = 330
                smTextPause.duration = 0
                smTextOpAnim.from = 1.0; smTextOpAnim.to = 0.0; smTextOpAnim.duration = 100
                smBodyPause.duration = 0
                smBodyOpAnim.from = bodyOpFrom; smBodyOpAnim.to = bodyOpTo; smBodyOpAnim.duration = 140
                smBodyYAnim.from = bodyYFrom; smBodyYAnim.to = bodyYTo; smBodyYAnim.duration = 230
                smHandoffPause.duration = 285
                smCapFadeAnim.duration = 75
                smRealBarFadeAnim.from = 0.0; smRealBarFadeAnim.to = 0.0; smRealBarFadeAnim.duration = 10
            }

            smXAnim.from = smFrom.x; smXAnim.to = smTo.x
            smYAnim.from = smFrom.y; smYAnim.to = smTo.y
            smWAnim.from = smFrom.w; smWAnim.to = smTo.w
            smHAnim.from = smFrom.h; smHAnim.to = smTo.h
            smRAnim.from = smFrom.r; smRAnim.to = smTo.r
            searchMorphAnim.start()
        }

        pageNavAnim.start()
    }

    Component.onCompleted: {
        win.lastPageIndex = win.pageIndex
        win.lastNavDepth = win.navStack.length
        if (win.liveArtworkUrl !== "") {
            win.ambientArtA = win.liveArtworkUrl
            win.ambientSlotA = true
        }
        win.resetOtherPages(win.pageIndex)
        win.transitionsReady = true
    }

    function toggleFullscreen() {
        win.playerFullscreen = !win.playerFullscreen
        win.visibility = win.playerFullscreen ? Window.FullScreen : Window.Windowed
        win.revealPlayerControls()
    }

    function exitFullscreen() {
        if (!win.playerFullscreen)
            return
        win.playerFullscreen = false
        win.visibility = Window.Windowed
    }

    function revealPlayerControls() {
        win.controlsVisible = true
        controlsHideTimer.restart()
    }

    function setStackTop(target) {
        if (target === win.pageIndex)
            return
        if (win.pageIndex === 1 && target !== 1)
            searchPage.dropFocus()
        win.forwardStack = []
        if (target === 2 || target === 5 || target === 6) {
            const next = win.navStack.slice()
            next.push(target)
            win.navStack = next
        } else if (target === 0) {
            win.navStack = [0]
        } else {
            win.navStack = [0, target]
        }
        if (backend.status !== "")
            backend.clearStatus()
    }

    function navigateWithOrigin(target, sourceItem) {
        win.pendingOriginRect = win.captureOriginRect(sourceItem)
        win.pendingMorphKind = win.pendingOriginRect ? "origin" : ""
        win.setStackTop(target)
    }

    function navigateToSearch(sourceItem) {
        if (win.pageIndex === 1) {
            Qt.callLater(function() { searchPage.focusInput() })
            return
        }
        const fallbackItem = win.wideLayout ? navBar.searchTriggerItem : (win.pageIndex === 0 ? homePage.searchTriggerItem : null)
        const rect = win.captureOriginRect(sourceItem || fallbackItem)
            || (win.rectMatchesWindow(win.lastSearchOriginRect) ? win.lastSearchOriginRect : null)
        win.pendingOriginRect = rect
        win.pendingMorphKind = rect ? "search" : ""
        if (rect)
            win.lastSearchOriginRect = rect
        win.focusSearchAfterMorph = true
        win.setStackTop(1)
    }

    function openAnimeDetails(anilistId, sourceItem) {
        if (!anilistId)
            return
        win.forwardStack = []
        const rect = win.captureOriginRect(sourceItem)
        win.pendingOriginRect = rect
        win.pendingMorphKind = rect ? "details" : ""
        if (rect)
            win.lastDetailsOriginRect = rect
        detailsPage.resetForNewAnime()
        backend.selectAnime(anilistId)
        win.setStackTop(2)
    }

    function openPlayer() {
        win.setStackTop(5)
    }

    function goBack() {
        if (releaseSheet.opened) {
            releaseSheet.close()
            return
        }
        if (help.opened) {
            help.close()
            return
        }
        if (win.playerFullscreen) {
            win.exitFullscreen()
            return
        }
        if (win.pageIndex === 1)
            searchPage.dropFocus()
        if (win.navStack.length > 1) {
            const popped = win.navStack[win.navStack.length - 1]
            if (popped !== 5 || backend.playerPlaying) {
                const fwd = win.forwardStack.slice()
                fwd.push(popped)
                win.forwardStack = fwd
            }
            win.navStack = win.navStack.slice(0, win.navStack.length - 1)
            return
        }
        win.navStack = [0]
    }

    function goForward() {
        if (releaseSheet.opened || help.opened || win.forwardStack.length === 0)
            return
        const fwd = win.forwardStack.slice()
        const target = fwd.pop()
        win.forwardStack = fwd
        if (target === win.pageIndex)
            return
        if (target === 5 && !backend.playerPlaying)
            return
        if (win.pageIndex === 1 && target !== 1)
            searchPage.dropFocus()
        const next = win.navStack.slice()
        next.push(target)
        win.navStack = next
    }

    function moveSelection(delta) {
        if (win.pageIndex === 1)
            searchPage.moveSelection(delta)
        else if (win.pageIndex === 2)
            detailsPage.moveSelection(delta)
    }

    function activateSelection() {
        if (win.pageIndex === 1)
            searchPage.activateSelection()
        else if (win.pageIndex === 2)
            detailsPage.activateSelection()
    }

    Timer {
        id: statusAutoClear
        interval: 5500
        onTriggered: {
            if (backend.error === "" && backend.status !== "")
                backend.clearStatus()
        }
    }

    Timer {
        id: controlsHideTimer
        interval: 3000
        onTriggered: {
            if (win.pageIndex === 5 && backend.playerPlaying && !backend.playerPaused && !backend.preparing && !playerPage.menuOpen)
                win.controlsVisible = false
        }
    }

    Connections {
        target: backend
        function onReleaseSheetOpenChanged() {
            if (backend.releaseSheetOpen)
                releaseSheet.open()
            else if (releaseSheet.opened)
                releaseSheet.close()
        }
        function onStatusChanged() {
            if (backend.status !== "" && backend.error === "")
                statusAutoClear.restart()
            else
                statusAutoClear.stop()
        }
        function onPlayerPlayingChanged() {
            if (backend.playerPlaying) {
                win.videoLoaded = true
                win.revealPlayerControls()
                if (win.pageIndex !== 5)
                    win.openPlayer()
            } else {
                win.exitFullscreen()
                win.controlsVisible = true
                controlsHideTimer.stop()
            }
        }
    }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: win.setStackTop(0) }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: win.navigateToSearch(null) }
    Shortcut { sequence: "/"; enabled: !win.typing; onActivated: win.navigateToSearch(null) }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: win.setStackTop(4) }
    Shortcut { sequence: "4"; enabled: !win.typing; onActivated: win.setStackTop(3) }
    Shortcut { sequence: "5"; enabled: !win.typing; onActivated: win.setStackTop(6) }
    Shortcut { sequence: "Backspace"; enabled: !win.typing; onActivated: win.goBack() }
    Shortcut { sequence: "Alt+Left"; enabled: !win.typing; onActivated: win.goBack() }
    Shortcut { sequence: "Alt+Right"; enabled: !win.typing; onActivated: win.goForward() }
    Shortcut { sequence: "Escape"; enabled: !help.opened && !releaseSheet.opened; onActivated: {
        if (win.typing)
            searchPage.dropFocus()
        else if (win.playerFullscreen)
            win.exitFullscreen()
        else
            win.goBack()
    } }
    Shortcut { sequence: "Up"; enabled: !win.typing && !releaseSheet.opened; onActivated: win.moveSelection(-1) }
    Shortcut { sequence: "Down"; enabled: !win.typing && !releaseSheet.opened; onActivated: win.moveSelection(1) }
    Shortcut { sequence: "Left"; enabled: !win.typing && !releaseSheet.opened && win.pageIndex === 5 && backend.playerPlaying; onActivated: { backend.seekPlayerRelative(-10000); win.revealPlayerControls() } }
    Shortcut { sequence: "Right"; enabled: !win.typing && !releaseSheet.opened && win.pageIndex === 5 && backend.playerPlaying; onActivated: { backend.seekPlayerRelative(10000); win.revealPlayerControls() } }
    Shortcut { sequence: "F"; enabled: !win.typing && !releaseSheet.opened && win.pageIndex === 5; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "M"; enabled: !win.typing && !releaseSheet.opened && (win.pageIndex === 5 || backend.playerPlaying); onActivated: { backend.setPlayerMuted(!backend.playerMuted); win.revealPlayerControls() } }
    Shortcut { sequence: "Return"; enabled: !win.typing && !help.opened && !releaseSheet.opened; onActivated: win.activateSelection() }
    Shortcut { sequence: "Space"; enabled: !win.typing && (backend.playerPlaying || win.pageIndex === 5); onActivated: {
        if (backend.playerPlaying) {
            if (backend.playerPaused)
                backend.resumePlayer()
            else
                backend.pausePlayer()
            win.revealPlayerControls()
        }
    } }

    // ---- Calm monochrome studio backdrop + dynamic artwork-tinted atmospheric wash ----
    Item {
        id: ambientBackdrop
        anchors.fill: parent
        z: 0
        visible: win.pageIndex !== 5

        Rectangle {
            anchors.fill: parent
            color: win.bgColor
            Behavior on color { ColorAnimation { duration: 240; easing.type: Easing.OutCubic } }
        }

        // Subtle calm monochrome studio luminance gradient (no neon blobs)
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop {
                    position: 0.0
                    color: win.isLight ? Qt.rgba(1, 1, 1, 0.42) : Qt.rgba(1, 1, 1, 0.032)
                }
                GradientStop {
                    position: 0.55
                    color: "transparent"
                }
                GradientStop {
                    position: 1.0
                    color: win.isLight ? Qt.rgba(0, 0, 0, 0.025) : Qt.rgba(0, 0, 0, 0.22)
                }
            }
        }

        // Crossfading micro-downscaled artwork sources (120x68 ≈ ~32 KB RAM each!)
        // produce a pure abstract Apple Music color wash with ZERO distracting silhouettes.
        Image {
            id: ambientArtAImg
            anchors.fill: parent
            source: (win.glassEffects && win.gpuEffectsAvailable && win.pageIndex !== 5) ? win.ambientArtA : ""
            sourceSize.width: 120
            sourceSize.height: 68
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectCrop
            visible: false
        }

        Image {
            id: ambientArtBImg
            anchors.fill: parent
            source: (win.glassEffects && win.gpuEffectsAvailable && win.pageIndex !== 5) ? win.ambientArtB : ""
            sourceSize.width: 120
            sourceSize.height: 68
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectCrop
            visible: false
        }

        // Low-res cached blur layers (256x160 => ~25x faster than full-screen blur on integrated GPUs, silky 60fps!).
        MultiEffect {
            anchors.fill: parent
            source: ambientArtAImg
            autoPaddingEnabled: false
            blurEnabled: win.gpuEffectsAvailable
            blur: 1.0
            blurMax: 32
            saturation: win.isLight ? 0.05 : 0.12
            brightness: win.isLight ? 0.12 : -0.12
            layer.enabled: win.gpuEffectsAvailable && opacity > 0.005
            layer.smooth: true
            layer.textureSize: Qt.size(256, 160)
            opacity: (win.ambientSlotA && win.glassEffects && win.gpuEffectsAvailable && ambientArtAImg.status === Image.Ready)
                ? (win.isLight ? 0.22 : 0.28)
                : 0.0
            visible: win.gpuEffectsAvailable && opacity > 0.005
            Behavior on opacity { NumberAnimation { duration: 600; easing.type: Easing.OutCubic } }
        }

        MultiEffect {
            anchors.fill: parent
            source: ambientArtBImg
            autoPaddingEnabled: false
            blurEnabled: win.gpuEffectsAvailable
            blur: 1.0
            blurMax: 32
            saturation: win.isLight ? 0.05 : 0.12
            brightness: win.isLight ? 0.12 : -0.12
            layer.enabled: win.gpuEffectsAvailable && opacity > 0.005
            layer.smooth: true
            layer.textureSize: Qt.size(256, 160)
            opacity: (!win.ambientSlotA && win.glassEffects && win.gpuEffectsAvailable && ambientArtBImg.status === Image.Ready)
                ? (win.isLight ? 0.22 : 0.28)
                : 0.0
            visible: win.gpuEffectsAvailable && opacity > 0.005
            Behavior on opacity { NumberAnimation { duration: 600; easing.type: Easing.OutCubic } }
        }
    }

    // Single shared half-resolution pre-blurred backdrop texture (pauses during page transitions for locked 60/120fps).
    ShaderEffectSource {
        id: sharedBackdropSource
        anchors.fill: parent
        sourceItem: ambientBackdrop
        hideSource: false
        live: win.glassEffects && win.gpuEffectsAvailable && win.pageIndex !== 5 && !win.transitionRunning
        smooth: true
        textureSize: Qt.size(
            Math.max(1, Math.round(ambientBackdrop.width * 0.5)),
            Math.max(1, Math.round(ambientBackdrop.height * 0.5)))
        visible: false
    }

    // Live blurred snapshot of shell content used strictly while a modal sheet is open.
    ShaderEffectSource {
        id: popupBackdropSource
        anchors.fill: parent
        sourceItem: root
        hideSource: false
        live: (help.opened || releaseSheet.opened) && win.glassEffects && win.gpuEffectsAvailable
        smooth: true
        textureSize: Qt.size(
            Math.max(1, Math.round(root.width * 0.35)),
            Math.max(1, Math.round(root.height * 0.35)))
        visible: false
    }

    MultiEffect {
        id: popupBlurredLayer
        anchors.fill: parent
        source: popupBackdropSource
        autoPaddingEnabled: false
        blurEnabled: (help.opened || releaseSheet.opened) && win.glassEffects && win.gpuEffectsAvailable
        blur: 0.85
        blurMax: 42
        saturation: 0.26
        visible: false
    }

    // Live blurred content layer strictly while MiniPlayer floats over scrolling lists.
    ShaderEffectSource {
        id: miniBackdropSource
        x: shellPane.x + content.x
        y: shellPane.y + content.y
        width: Math.max(1, content.width)
        height: Math.max(1, content.height)
        sourceItem: content
        hideSource: false
        live: miniPlayer.showBar && !win.transitionRunning && win.glassEffects && win.gpuEffectsAvailable && win.pageIndex !== 5
        smooth: true
        textureSize: Qt.size(
            Math.max(1, Math.round(content.width * 0.28)),
            Math.max(1, Math.round(content.height * 0.28)))
        visible: false
    }

    MultiEffect {
        id: miniBlurredLayer
        x: miniBackdropSource.x
        y: miniBackdropSource.y
        width: miniBackdropSource.width
        height: miniBackdropSource.height
        source: miniBackdropSource
        autoPaddingEnabled: false
        blurEnabled: miniPlayer.showBar && !win.transitionRunning && win.glassEffects && win.gpuEffectsAvailable && win.pageIndex !== 5
        blur: 0.80
        blurMax: 32
        saturation: 0.26
        visible: false
    }

    Item {
        id: root
        anchors.fill: parent
        z: 1
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
        state: (win.pageIndex === 5) ? "fullscreen" : (win.wideLayout ? "wide" : "narrow")

        TapHandler {
            acceptedButtons: Qt.BackButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: win.goBack()
        }

        TapHandler {
            acceptedButtons: Qt.ForwardButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: win.goForward()
        }

        states: [
            State {
                name: "fullscreen"
                PropertyChanges { navBar.visible: false }
                AnchorChanges {
                    target: shellPane
                    anchors.left: root.left
                    anchors.top: root.top
                    anchors.right: root.right
                    anchors.bottom: root.bottom
                }
            },
            State {
                name: "wide"
                PropertyChanges {
                    navBar.visible: true
                    navBar.height: 66
                }
                AnchorChanges {
                    target: navBar
                    anchors.left: root.left
                    anchors.top: root.top
                    anchors.right: root.right
                    anchors.bottom: undefined
                }
                AnchorChanges {
                    target: shellPane
                    anchors.left: root.left
                    anchors.top: root.top
                    anchors.right: root.right
                    anchors.bottom: root.bottom
                }
            },
            State {
                name: "narrow"
                PropertyChanges {
                    navBar.visible: true
                    navBar.height: 68
                }
                AnchorChanges {
                    target: navBar
                    anchors.left: root.left
                    anchors.top: undefined
                    anchors.right: root.right
                    anchors.bottom: root.bottom
                }
                AnchorChanges {
                    target: shellPane
                    anchors.left: root.left
                    anchors.top: root.top
                    anchors.right: root.right
                    anchors.bottom: navBar.top
                }
            }
        ]

        readonly property bool pageScrolled: (win.pageIndex === 0 && homePage.contentY > 12)
            || (win.pageIndex === 2 && detailsPage.contentY > 24)
            || (win.pageIndex === 6 && settingsPage.contentY > 12)

        NavRail {
            id: navBar
            objectName: "navBar"
            wide: win.wideLayout
            currentPage: win.pageIndex
            scrolled: root.pageScrolled
            libraryCount: backend.library.length
            activeDownloadsCount: win.activeDownloadsCount
            glassEffects: win.glassEffects
            isLight: win.isLight
            chromeColor: win.chromeColor
            hoverColor: win.hoverColor
            accentColor: win.accentColor
            accentFgColor: win.accentFgColor
            fgColor: win.fgColor
            borderColor: win.borderColor
            subtleColor: win.subtleColor
            highlightColor: win.highlightColor
            effRadius: win.effRadius
            backdropItem: win.sharedBackdrop
            z: 20
            onNavigateFrom: function(target, sourceItem) {
                if (target === 1)
                    win.navigateToSearch(sourceItem)
                else
                    win.navigateWithOrigin(target, sourceItem)
            }
            onShowShortcuts: help.opened ? help.close() : help.open()
        }

        Item {
            id: shellPane

            // Floating centered Apple Liquid Glass toast capsule for errors and status
            Item {
                id: banner
                anchors.top: parent.top
                anchors.topMargin: win.wideLayout ? 70 : 14
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width - 40, Math.max(260, bannerRow.implicitWidth + 32))
                readonly property bool shown: (win.pageIndex === 5) ? (!win.playerFullscreen && backend.error !== "") : (backend.error !== "" || backend.status !== "")
                height: 40
                opacity: shown ? 1.0 : 0.0
                scale: shown ? 1.0 : 0.94
                visible: opacity > 0.01
                z: 25

                transform: Translate {
                    y: banner.shown ? 0 : -18
                    Behavior on y { NumberAnimation { duration: 280; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0] } }
                }

                Behavior on opacity { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutQuint } }

                GlassSurface {
                    anchors.fill: parent
                    radius: 20
                    glassEnabled: win.glassEffects
                    isLight: win.isLight
                    elevated: true
                    backdropItem: win.sharedBackdrop
                    surfaceColor: backend.error !== "" ? win.dangerColor : win.surfaceColor
                    fillOpacity: backend.error !== "" ? 0.86 : (win.isLight ? 0.82 : 0.72)
                    borderColor: backend.error !== ""
                        ? Qt.rgba(1, 1, 1, 0.28)
                        : win.borderColor
                    highlightColor: "#ffffff"
                }

                RowLayout {
                    id: bannerRow
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 8
                    spacing: 9

                    AppIcon {
                        name: backend.error !== "" ? "alert" : "info"
                        Layout.preferredWidth: 15
                        Layout.preferredHeight: 15
                        color: backend.error !== "" ? "#ffffff" : win.accentColor
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 520
                        text: backend.error !== "" ? backend.error : backend.status
                        color: backend.error !== "" ? "#ffffff" : win.fgColor
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                    }

                    Rectangle {
                        radius: 12
                        color: dMouse.containsMouse
                            ? (backend.error !== "" ? Qt.rgba(0, 0, 0, 0.24) : (win.isLight ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.16)))
                            : (backend.error !== "" ? Qt.rgba(0, 0, 0, 0.14) : (win.isLight ? Qt.rgba(0, 0, 0, 0.05) : Qt.rgba(1, 1, 1, 0.09)))
                        Layout.preferredWidth: dismissLbl.implicitWidth + 16
                        Layout.preferredHeight: 24
                        scale: dMouse.pressed ? 0.93 : 1.0
                        transformOrigin: Item.Center
                        Behavior on color { ColorAnimation { duration: 110 } }
                        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                        Label {
                            id: dismissLbl
                            anchors.centerIn: parent
                            text: qsTr("Dismiss")
                            color: backend.error !== "" ? "#ffffff" : win.fgColor
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: dMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.error !== "" ? backend.clearError() : backend.clearStatus()
                        }
                    }
                }
            }

            MiniPlayer {
                id: miniPlayer
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                z: 15
                preparing: backend.preparing && win.pageIndex !== 5
                preparingTitle: backend.preparingTitle
                preparingText: backend.preparingText
                preparingProgress: backend.preparingProgress
                playing: backend.playerPlaying && win.pageIndex !== 5
                paused: backend.playerPaused
                buffering: backend.playerBuffering
                playerTitle: backend.playerTitle
                playerSubtitle: backend.playerSubtitle
                playerCoverUrl: backend.playerCoverUrl
                positionMs: backend.playerPositionMs
                durationMs: backend.playerDurationMs
                glassEffects: win.glassEffects
                isLight: win.isLight
                chromeColor: win.chromeColor
                hoverColor: win.hoverColor
                accentColor: win.accentColor
                accentFgColor: win.accentFgColor
                fgColor: win.fgColor
                borderColor: win.borderColor
                subtleColor: win.subtleColor
                highlightColor: win.highlightColor
                dangerColor: win.dangerColor
                effRadius: win.effRadius
                backdropItem: (win.glassEffects && win.gpuEffectsAvailable && miniPlayer.showBar) ? miniBlurredLayer : win.sharedBackdrop
                onCancelPreparing: backend.cancelPreparing()
                onTogglePlayPause: backend.playerPaused ? backend.resumePlayer() : backend.pausePlayer()
                onStopPlayback: backend.stopPlayer()
                onSeekTo: function(ms) { backend.seekPlayer(ms) }
                onExpand: win.openPlayer()
            }

            // Dual-layer Apple navigation container (supports simultaneous push/pop & tab crossfades)
            Item {
                id: content
                anchors.fill: parent
                clip: true

                HomePage {
                    id: homePage
                    anchors.fill: parent
                    transformOrigin: Item.Center
                    activePage: win.pageIndex === 0 && win.active && !win.transitionRunning
                    topInset: win.wideLayout ? 66 : 0
                    activeDownloadsCount: win.activeDownloadsCount
                    onOpenLibraryFrom: function(src) { win.libraryTab = 0; win.navigateWithOrigin(4, src) }
                    onOpenDownloadsFrom: function(src) { win.navigateWithOrigin(3, src) }
                    onOpenGenreFrom: function(genre, src) {
                        win.navigateWithOrigin(1, src)
                        backend.browseGenre(genre)
                    }
                    heroItems: win.heroItems
                    rightToLeft: win.rightToLeft
                    glassEffects: win.glassEffects
                    isLight: win.isLight
                    bgColor: win.bgColor
                    surfaceColor: win.surfaceColor
                    chromeColor: win.chromeColor
                    hoverColor: win.hoverColor
                    accentColor: win.accentColor
                    accentFgColor: win.accentFgColor
                    fgColor: win.fgColor
                    borderColor: win.borderColor
                    subtleColor: win.subtleColor
                    highlightColor: win.highlightColor
                    dangerColor: win.dangerColor
                    successColor: win.successColor
                    effRadius: win.effRadius
                    backdropItem: win.sharedBackdrop
                    onHeroArtworkChanged: function(url) {
                        if (url && url !== "")
                            win.activeHeroArtworkUrl = url
                    }
                    onOpenAnimeFrom: function(id, src) { win.openAnimeDetails(id, src) }
                    onOpenSearchFrom: function(src) { win.navigateToSearch(src) }
                    onOpenHistoryFrom: function(src) { win.libraryTab = 1; win.navigateWithOrigin(4, src) }
                }

                SearchPage {
                    id: searchPage
                    anchors.fill: parent
                    transformOrigin: Item.Center
                    activePage: win.pageIndex === 1 && win.active
                    topInset: win.wideLayout ? 66 : 0
                    glassEffects: win.glassEffects
                    isLight: win.isLight
                    bgColor: win.bgColor
                    surfaceColor: win.surfaceColor
                    chromeColor: win.chromeColor
                    hoverColor: win.hoverColor
                    accentColor: win.accentColor
                    accentFgColor: win.accentFgColor
                    fgColor: win.fgColor
                    borderColor: win.borderColor
                    subtleColor: win.subtleColor
                    highlightColor: win.highlightColor
                    dangerColor: win.dangerColor
                    successColor: win.successColor
                    effRadius: win.effRadius
                    backdropItem: win.sharedBackdrop
                    onOpenAnimeFrom: function(id, src) { win.openAnimeDetails(id, src) }
                }

                DetailsPage {
                    id: detailsPage
                    anchors.fill: parent
                    transformOrigin: Item.Center
                    activePage: win.pageIndex === 2 && win.active
                    topInset: win.wideLayout ? 66 : 0
                    rightToLeft: win.rightToLeft
                    glassEffects: win.glassEffects
                    isLight: win.isLight
                    bgColor: win.bgColor
                    surfaceColor: win.surfaceColor
                    chromeColor: win.chromeColor
                    hoverColor: win.hoverColor
                    accentColor: win.accentColor
                    accentFgColor: win.accentFgColor
                    fgColor: win.fgColor
                    borderColor: win.borderColor
                    subtleColor: win.subtleColor
                    highlightColor: win.highlightColor
                    dangerColor: win.dangerColor
                    successColor: win.successColor
                    effRadius: win.effRadius
                    backdropItem: win.sharedBackdrop
                    onBackRequested: win.goBack()
                }

                DownloadsPage {
                    id: downloadsPage
                    anchors.fill: parent
                    transformOrigin: Item.Center
                    activeDownloadsCount: win.activeDownloadsCount
                    topInset: win.wideLayout ? 66 : 0
                    glassEffects: win.glassEffects
                    isLight: win.isLight
                    bgColor: win.bgColor
                    surfaceColor: win.surfaceColor
                    chromeColor: win.chromeColor
                    hoverColor: win.hoverColor
                    accentColor: win.accentColor
                    accentFgColor: win.accentFgColor
                    fgColor: win.fgColor
                    borderColor: win.borderColor
                    subtleColor: win.subtleColor
                    highlightColor: win.highlightColor
                    dangerColor: win.dangerColor
                    successColor: win.successColor
                    effRadius: win.effRadius
                    backdropItem: win.sharedBackdrop
                }

                LibraryPage {
                    id: libraryPage
                    anchors.fill: parent
                    transformOrigin: Item.Center
                    libraryTab: win.libraryTab
                    topInset: win.wideLayout ? 66 : 0
                    glassEffects: win.glassEffects
                    isLight: win.isLight
                    bgColor: win.bgColor
                    surfaceColor: win.surfaceColor
                    chromeColor: win.chromeColor
                    hoverColor: win.hoverColor
                    accentColor: win.accentColor
                    accentFgColor: win.accentFgColor
                    fgColor: win.fgColor
                    borderColor: win.borderColor
                    subtleColor: win.subtleColor
                    highlightColor: win.highlightColor
                    dangerColor: win.dangerColor
                    successColor: win.successColor
                    effRadius: win.effRadius
                    backdropItem: win.sharedBackdrop
                    onOpenAnimeFrom: function(id, src) { win.openAnimeDetails(id, src) }
                    onTabChanged: function(tab) { win.libraryTab = tab }
                }

                PlayerPage {
                    id: playerPage
                    anchors.fill: parent
                    transformOrigin: Item.Center
                    videoLoaded: win.videoLoaded
                    playerFullscreen: win.playerFullscreen
                    controlsVisible: win.controlsVisible
                    rightToLeft: win.rightToLeft
                    glassEffects: win.glassEffects
                    isLight: win.isLight
                    bgColor: win.bgColor
                    surfaceColor: win.surfaceColor
                    chromeColor: win.chromeColor
                    hoverColor: win.hoverColor
                    accentColor: win.accentColor
                    accentFgColor: win.accentFgColor
                    fgColor: win.fgColor
                    borderColor: win.borderColor
                    subtleColor: win.subtleColor
                    highlightColor: win.highlightColor
                    dangerColor: win.dangerColor
                    successColor: win.successColor
                    effRadius: win.effRadius
                    backdropItem: null
                    onBackRequested: win.goBack()
                    onToggleFullscreenRequested: win.toggleFullscreen()
                    onRevealControlsRequested: win.revealPlayerControls()
                }

                SettingsPage {
                    id: settingsPage
                    anchors.fill: parent
                    transformOrigin: Item.Center
                    activePage: win.pageIndex === 6 && win.active
                    topInset: win.wideLayout ? 66 : 0
                    rightToLeft: win.rightToLeft
                    glassEffects: win.glassEffects
                    isLight: win.isLight
                    bgColor: win.bgColor
                    surfaceColor: win.surfaceColor
                    chromeColor: win.chromeColor
                    hoverColor: win.hoverColor
                    accentColor: win.accentColor
                    accentFgColor: win.accentFgColor
                    fgColor: win.fgColor
                    borderColor: win.borderColor
                    subtleColor: win.subtleColor
                    highlightColor: win.highlightColor
                    dangerColor: win.dangerColor
                    successColor: win.successColor
                    effRadius: win.effRadius
                    backdropItem: win.sharedBackdrop
                    onBackRequested: win.goBack()
                    onShowShortcutsRequested: help.open()
                }
            }
        }

        ReleaseSheet {
            id: releaseSheet
            objectName: "releaseSheet"
            anchors.centerIn: Overlay.overlay
            width: Math.min(win.width - 48, 860)
            height: Math.min(win.height - 64, 680)
            episodeTitle: backend.selectedEpisode.title || ""
            animeTitle: backend.currentAnime.displayTitle || ""
            releases: backend.releases
            subQualities: backend.subQualities
            dubQualities: backend.dubQualities
            loading: backend.releasesLoading
            errorText: backend.releasesError
            torrentAvailable: backend.torrentAvailable
            torrentUnavailableReason: backend.torrentUnavailableReason
            rightToLeft: win.rightToLeft
            glassEffects: win.glassEffects
            isLight: win.isLight
            bgColor: win.bgColor
            surfaceColor: win.surfaceColor
            chromeColor: win.chromeColor
            hoverColor: win.hoverColor
            accentColor: win.accentColor
            accentFgColor: win.accentFgColor
            fgColor: win.fgColor
            borderColor: win.borderColor
            subtleColor: win.subtleColor
            highlightColor: win.highlightColor
            dangerColor: win.dangerColor
            successColor: win.successColor
            effRadius: win.effRadius
            backdropItem: (win.glassEffects && win.gpuEffectsAvailable && releaseSheet.opened) ? popupBlurredLayer : null
            onClosed: backend.closeReleaseSheet()
            onRetryRequested: backend.retryEpisodeReleases()
            onManualSearchRequested: function(q) { backend.searchReleasesManual(q) }
            onCopyMagnetRequested: function(m) { backend.copyMagnet(m) }
            onDownloadRequested: function(r) { backend.downloadRelease(r) }
            onStreamRequested: function(r) { backend.streamRelease(r) }
            onOpenMagnetRequested: function(m) { backend.openMagnet(m) }
        }

        // Floating Liquid Glass morphing Search capsule (runs strictly during Search expand/collapse).
        GlassSurface {
            id: searchMorphCapsule
            parent: win.contentItem
            z: 50
            visible: false
            enabled: false
            glassEnabled: win.glassEffects
            isLight: win.isLight
            elevated: true
            clipContent: true
            backdropItem: win.sharedBackdrop
            surfaceColor: win.surfaceColor
            borderColor: win.isLight
                ? Qt.rgba(win.accentColor.r, win.accentColor.g, win.accentColor.b, 0.42)
                : Qt.rgba(1, 1, 1, 0.28)
            highlightColor: win.highlightColor
            fillOpacity: win.isLight ? 0.78 : 0.58

            AppIcon {
                id: smIcon
                anchors.left: parent.left
                anchors.leftMargin: Math.min(18, Math.max(0, (searchMorphCapsule.width - 17) * 0.5))
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                width: 17
                height: 17
                color: win.searchMorphTextOpacity > 0.4 ? win.fgColor : win.subtleColor
                Behavior on color { ColorAnimation { duration: 150 } }
            }

            Label {
                anchors.left: smIcon.right
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                // Fixed width prevents CPU text re-eliding every frame during liquid width morph (locked 60fps).
                width: 560
                text: win.searchMorphText
                font.pixelSize: 15
                color: backend.query.length > 0 ? win.fgColor : win.subtleColor
                elide: Text.ElideRight
                opacity: win.searchMorphTextOpacity * Math.max(0.0, Math.min(1.0, (searchMorphCapsule.width - 140) / 140))
            }
        }

        // Authentic macOS frosted glass Shortcuts sheet
        Popup {
            id: help
            objectName: "help"
            anchors.centerIn: Overlay.overlay
            modal: true
            focus: true
            transformOrigin: Item.Center
            leftPadding: 28
            rightPadding: 28
            topPadding: 22
            bottomPadding: 24
            contentWidth: Math.max(410, helpColumn.implicitWidth)
            enter: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 210; easing.type: Easing.OutCubic }
                    NumberAnimation {
                        property: "scale"
                        from: 0.94
                        to: 1.0
                        duration: 280
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0]
                    }
                }
            }
            exit: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 130; easing.type: Easing.InCubic }
                    NumberAnimation { property: "scale"; from: 1.0; to: 0.96; duration: 130; easing.type: Easing.InCubic }
                }
            }
            background: GlassSurface {
                radius: 20
                glassEnabled: win.glassEffects
                isLight: win.isLight
                surfaceColor: win.surfaceColor
                borderColor: win.borderColor
                highlightColor: win.highlightColor
                backdropItem: (win.glassEffects && win.gpuEffectsAvailable && help.opened) ? popupBlurredLayer : null
                elevated: true
                fillOpacity: win.glassEffects
                    ? (win.isLight ? 0.78 : 0.68)
                    : 1.0
                sheenStrength: 1.0
            }
            Overlay.modal: Rectangle {
                color: Qt.rgba(0, 0, 0, win.isLight ? 0.28 : 0.50)
                opacity: help.opened ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            }

            ColumnLayout {
                id: helpColumn
                width: parent.width
                spacing: 12
                LayoutMirroring.enabled: win.rightToLeft
                LayoutMirroring.childrenInherit: true

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    AppIcon {
                        name: "keyboard"
                        Layout.preferredWidth: 17
                        Layout.preferredHeight: 17
                        color: win.fgColor
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Shortcuts")
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                        font.letterSpacing: -0.2
                        color: win.fgColor
                        horizontalAlignment: Text.AlignLeft
                    }

                    Rectangle {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        radius: 14
                        color: hCloseMouse.containsMouse
                            ? (win.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.12))
                            : (win.isLight ? Qt.rgba(0, 0, 0, 0.04) : Qt.rgba(1, 1, 1, 0.06))
                        scale: hCloseMouse.pressed ? 0.92 : 1.0
                        transformOrigin: Item.Center
                        Behavior on color { ColorAnimation { duration: 110 } }
                        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                        AppIcon {
                            anchors.centerIn: parent
                            name: "close"
                            width: 13
                            height: 13
                            strokeWidth: 1.9
                            color: win.subtleColor
                        }

                        MouseArea {
                            id: hCloseMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: help.close()
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: win.isLight ? Qt.rgba(0, 0, 0, 0.07) : Qt.rgba(1, 1, 1, 0.09)
                }

                Repeater {
                    model: [
                        { keys: qsTr("1"), action: qsTr("Home") },
                        { keys: qsTr("2, /"), action: qsTr("Search") },
                        { keys: qsTr("3"), action: qsTr("Library") },
                        { keys: qsTr("4"), action: qsTr("Downloads") },
                        { keys: qsTr("5"), action: qsTr("Settings") },
                        { keys: qsTr("↑ ↓"), action: qsTr("Move through results") },
                        { keys: qsTr("Return"), action: qsTr("Open or select item") },
                        { keys: qsTr("Backspace"), action: qsTr("Go back") },
                        { keys: qsTr("Space"), action: qsTr("Pause or resume playback") },
                        { keys: qsTr("← →"), action: qsTr("Seek backward or forward 10s") },
                        { keys: qsTr("F"), action: qsTr("Toggle fullscreen") },
                        { keys: qsTr("M"), action: qsTr("Mute or unmute") },
                        { keys: qsTr("?"), action: qsTr("Show or hide these shortcuts") },
                        { keys: qsTr("Q"), action: qsTr("Quit") }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 18

                        Rectangle {
                            Layout.preferredWidth: 108
                            Layout.preferredHeight: 24
                            radius: 6
                            color: win.isLight
                                ? Qt.rgba(0, 0, 0, 0.05)
                                : Qt.rgba(1, 1, 1, 0.08)
                            border.color: win.isLight
                                ? Qt.rgba(0, 0, 0, 0.09)
                                : Qt.rgba(1, 1, 1, 0.12)
                            border.width: 1

                            Label {
                                anchors.centerIn: parent
                                text: modelData.keys
                                color: win.fgColor
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData.action
                            color: win.subtleColor
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignLeft
                        }
                    }
                }
            }
        }
    }
}
