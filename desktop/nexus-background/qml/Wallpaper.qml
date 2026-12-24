import QtQuick
import Nexus.UI

// The NEXUS wallpaper. Only this file knows how it is drawn, so an animated
// one can replace the gradient. `active` is false while a picture covers it.
Item {
    id: root

    property bool active: true

    visible: active

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Theme.colors.background
            }
            GradientStop {
                position: 0.55
                color: Theme.colors.accentSubtle
            }
            GradientStop {
                position: 1
                color: Qt.tint(Theme.colors.accentSubtle, Qt.alpha(Theme.colors.accent, 0.35))
            }
        }
    }
}
