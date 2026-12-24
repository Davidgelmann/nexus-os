import QtQuick
import Nexus.UI
import Nexus.ShellKit

// The launcher button: the NEXUS mark on a tile, sized like the icons.
Item {
    id: root

    property bool hovered: false
    property bool pressed: false

    Accessible.ignored: true

    Rectangle {
        // Icon themes leave a margin around their pictures. So does this.
        anchors.fill: parent
        anchors.margins: Math.round(root.width / 12)
        radius: width * 0.28
        color: Theme.colors.accentSubtle
        border.width: 1
        border.color: Qt.alpha(Theme.colors.accent, 0.25)
    }

    NexusMark {
        anchors.centerIn: parent
        size: Math.round(root.width * 0.56)
        hovered: root.hovered
        scale: root.pressed ? 0.82 : 1

        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
    }
}
