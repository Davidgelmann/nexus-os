import QtQuick

// Default wallpaper, drawn from the palette. It never moves, so it costs
// nothing once it is on screen.
Item {
    id: root

    Loader {
        anchors.fill: parent
        sourceComponent: root.GraphicsInfo.api === GraphicsInfo.Software ? plain : ribbons
    }

    Component {
        id: ribbons

        ShaderEffect {
            readonly property vector2d sceneSize: Qt.vector2d(width, height)
            property color baseColor: Theme.colors.wallpaperBase
            property color primaryColor: Theme.colors.wallpaperPrimary
            property color secondaryColor: Theme.colors.wallpaperSecondary
            property color highlightColor: Theme.colors.wallpaperHighlight

            blending: false
            fragmentShader: "shaders/wallpaper.frag.qsb"

            Behavior on baseColor {
                ColorAnimation {
                    duration: Theme.durationSlow
                }
            }
            Behavior on primaryColor {
                ColorAnimation {
                    duration: Theme.durationSlow
                }
            }
            Behavior on secondaryColor {
                ColorAnimation {
                    duration: Theme.durationSlow
                }
            }
            Behavior on highlightColor {
                ColorAnimation {
                    duration: Theme.durationSlow
                }
            }
        }
    }

    // The software renderer has no shaders.
    Component {
        id: plain

        Rectangle {
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: Theme.colors.wallpaperSecondary
                }
                GradientStop {
                    position: 0.6
                    color: Theme.colors.wallpaperBase
                }
                GradientStop {
                    position: 1
                    color: Theme.colors.wallpaperPrimary
                }
            }
        }
    }
}
