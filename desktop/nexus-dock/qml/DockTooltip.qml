import QtQuick
import Nexus.UI
import Nexus.ShellKit

// The name of the application below the pointer. It glides from icon to icon.
Item {
    id: root

    property string text: ""
    property bool wanted: false
    property real center: 0
    // Width of the screen, which the label must not leave.
    property real limit: 0
    // The last text stays while the label fades out.
    property string shownText: ""

    property bool open: false

    onWantedChanged: {
        if (wanted) {
            delay.restart();
        } else {
            delay.stop();
            open = false;
        }
    }
    onTextChanged: {
        if (wanted) {
            shownText = text;
        }
    }

    Timer {
        id: delay

        interval: 350
        onTriggered: {
            root.shownText = root.text;
            root.open = true;
        }
    }

    x: Math.round(Math.max(Theme.spaceSm, Math.min(limit - width - Theme.spaceSm, center - width / 2)))
    width: Math.ceil(label.width) + 2 * Theme.spaceSm + Theme.spaceXs
    height: label.height + 2 * Theme.spaceXs + 2
    opacity: open ? 1 : 0
    visible: opacity > 0
    Accessible.ignored: true

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationFast
        }
    }
    Behavior on x {
        enabled: root.opacity > 0

        NumberAnimation {
            duration: Theme.durationFast
            easing.type: Easing.OutCubic
        }
    }

    ShellSurface {
        anchors.fill: parent
        radius: Theme.radiusMd

        NexusLabel {
            id: label

            anchors.centerIn: parent
            width: Math.min(implicitWidth, 280)
            text: root.shownText
            elide: Text.ElideRight
            wrapMode: Text.NoWrap
            maximumLineCount: 1
            Accessible.ignored: true
        }
    }
}
