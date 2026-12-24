pragma ComponentBehavior: Bound

import QtQuick

// Pane of glass, drawn behind the content of its parent. Inside a GlassScene it
// refracts the wallpaper. Without one it draws only tint, rim and shadow on a
// transparent window, and the compositor blurs what is behind. It is a solid
// surface when Reduce transparency is on or shaders are not available.
//
// The shadow is drawn outside the item. Do not put a pane below an item with
// `layer.enabled`: the pane would look up the wrong part of the wallpaper.
Item {
    id: root

    property real radius: Theme.radiusLg
    property color tint: Theme.colors.glassTint
    // Fill used instead of glass.
    property color solidColor: Theme.colors.surface
    // Height above the wallpaper, which sets the size of the shadow. 0 has none.
    property int elevation: 1
    // A highlight follows the pointer.
    property bool interactive: false

    readonly property bool solid: Theme.reducedTransparency || GraphicsInfo.api === GraphicsInfo.Software

    // Nearest scene around this pane, or null.
    readonly property GlassScene scene: {
        for (let ancestor = parent; ancestor; ancestor = ancestor.parent) {
            const found = ancestor as GlassScene;
            if (found)
                return found;
        }
        return null;
    }

    Loader {
        anchors.fill: parent
        sourceComponent: root.solid ? solidPane : glassPane
    }

    HoverHandler {
        id: hover

        parent: root.parent
        enabled: root.interactive && !root.solid
    }

    Component {
        id: solidPane

        Rectangle {
            radius: root.radius
            color: root.solidColor
            border.width: 1
            border.color: Theme.colors.border
        }
    }

    Component {
        id: glassPane

        Item {
            ShaderEffect {
                readonly property Item sharpBackdrop: root.scene?.sharpBackdrop ?? null
                readonly property Item softBackdrop: root.scene?.softBackdrop ?? null
                readonly property real radius: root.radius
                readonly property vector2d paneSize: Qt.vector2d(root.width, root.height)
                readonly property vector2d sceneSize: root.scene ? Qt.vector2d(root.scene.width, root.scene.height) : Qt.vector2d(1, 1)
                property vector2d pointer
                property real pointerGlow: hover.hovered ? 1 : 0
                // One more pixel for the smoothed outline.
                readonly property real padding: Math.ceil(shadowBlur + shadowOffset) + 1
                readonly property real shadowBlur: root.elevation > 0 ? 8 + 12 * root.elevation : 0
                readonly property real shadowOffset: 4 * root.elevation
                readonly property real bezel: 20
                readonly property real refraction: 44
                // Without a scene anything may be behind the pane, so the tint
                // has to hide more of it to keep text readable.
                readonly property color tintColor: root.scene ? root.tint : Qt.alpha(root.tint, Math.max(root.tint.a, 0.78))
                readonly property color rimColor: Theme.colors.glassRim
                readonly property color shadowColor: Theme.colors.glassShadow

                // An empty pane would still leave a dot of its smoothed outline.
                visible: root.width > 0 && root.height > 0
                anchors.fill: parent
                anchors.margins: -padding
                vertexShader: "shaders/glass.vert.qsb"
                fragmentShader: root.scene ? "shaders/glass.frag.qsb" : "shaders/glass-plain.frag.qsb"

                Behavior on pointerGlow {
                    NumberAnimation {
                        duration: Theme.durationNormal
                    }
                }

                // The highlight fades out where the pointer left.
                Binding on pointer {
                    when: hover.hovered
                    value: Qt.vector2d(hover.point.position.x - root.x - root.width / 2, hover.point.position.y - root.y - root.height / 2)
                    restoreMode: Binding.RestoreNone
                }
            }
        }
    }
}
