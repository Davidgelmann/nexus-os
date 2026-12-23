import QtQuick
import Nexus.UI
import Nexus.ShellKit

// One application in the grid. The grid draws the selection behind it.
Item {
    id: root

    property string name
    property string description
    property string icon
    property bool launching: false
    // 0 to 1 while the launcher opens.
    property real reveal: 1

    signal activated
    signal menuRequested(point position)

    opacity: reveal
    transform: Translate {
        y: (1 - root.reveal) * Theme.spaceMd
    }

    Accessible.role: Accessible.Button
    Accessible.name: root.name
    Accessible.description: root.description
    Accessible.onPressAction: root.activated()

    MouseArea {
        id: mouse

        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: event => {
            if (event.button === Qt.RightButton)
                root.menuRequested(Qt.point(event.x, event.y));
            else
                root.activated();
        }
        onPressAndHold: event => root.menuRequested(Qt.point(event.x, event.y))
    }

    NexusIcon {
        id: image

        anchors.horizontalCenter: parent.horizontalCenter
        y: 12
        name: root.icon === "" ? "application-x-executable" : root.icon
        size: 48
        scale: root.launching ? 1.18 : mouse.pressed ? 0.92 : 1

        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.OutBack
                easing.overshoot: 2
            }
        }
    }

    NexusLabel {
        anchors.top: image.bottom
        anchors.topMargin: Theme.spaceSm
        x: Theme.spaceXs
        width: root.width - 2 * Theme.spaceXs
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: Theme.fontCaption
        maximumLineCount: 2
        elide: Text.ElideRight
        text: root.name
        Accessible.ignored: true
    }
}
