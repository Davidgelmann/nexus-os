import QtQuick

// Fills a window with the wallpaper and lets every GlassSurface below it bend
// and blur that wallpaper. It must cover the whole window, because surfaces
// look up their backdrop by their position in the window.
//
// The wallpaper and its blurred copy are textures. They are drawn again only
// when the wallpaper changes, however much moves in front of them.
Item {
    id: root

    default property alias content: contentLayer.data

    // Dialogs and menus live here, above the content. See OverlayItem.
    readonly property Item overlay: overlayLayer
    property int modalCount: 0
    // Shortcuts of the content should not work while this is true.
    readonly property bool modal: modalCount > 0

    // Textures for GlassSurface.
    readonly property Item sharpBackdrop: sharp
    readonly property Item softBackdrop: soft

    readonly property int blurScale: 4
    readonly property size blurSize: Qt.size(Math.max(1, Math.ceil(width / blurScale)), Math.max(1, Math.ceil(height / blurScale)))

    NexusWallpaper {
        id: wallpaper

        anchors.fill: parent
    }

    ShaderEffectSource {
        id: sharp

        anchors.fill: parent
        sourceItem: root.GraphicsInfo.api === GraphicsInfo.Software ? null : wallpaper
        hideSource: true
        smooth: true
    }

    // Two passes, first across and then down, at a quarter of the size.
    ShaderEffect {
        id: across

        readonly property Item source: sharp
        readonly property vector2d texelStep: Qt.vector2d(1 / width, 0)

        width: root.blurSize.width
        height: root.blurSize.height
        visible: false
        fragmentShader: "shaders/blur.frag.qsb"
    }

    ShaderEffectSource {
        id: acrossTexture

        width: across.width
        height: across.height
        visible: false
        sourceItem: across
        textureSize: root.blurSize
        smooth: true
    }

    ShaderEffect {
        id: down

        readonly property Item source: acrossTexture
        readonly property vector2d texelStep: Qt.vector2d(0, 1 / height)

        width: root.blurSize.width
        height: root.blurSize.height
        visible: false
        fragmentShader: "shaders/blur.frag.qsb"
    }

    ShaderEffectSource {
        id: soft

        width: down.width
        height: down.height
        visible: false
        sourceItem: down
        textureSize: root.blurSize
        smooth: true
    }

    Item {
        id: contentLayer

        anchors.fill: parent
    }

    Item {
        id: overlayLayer

        anchors.fill: parent
    }
}
