import QtQuick
import Nexus.UI
import Nexus.ShellKit

// Text for the button under the mouse, if that button is in this window.
ShellSurface {
    id: root

    readonly property Item button: Metrics.hovered && Metrics.hovered.Window.window === root.Window.window && Metrics.hoveredText !== "" ? Metrics.hovered : null
    property bool shown: false

    // Moves only when a new button is shown, not while fading out.
    onButtonChanged: {
        if (button)
            delay.restart();
        else {
            delay.stop();
            shown = false;
        }
    }

    function place(): void {
        const middle = button.mapToItem(parent, button.width / 2, 0).x;
        x = Math.round(Math.max(Theme.spaceSm, Math.min(middle - width / 2, parent.width - width - Theme.spaceSm)));
    }

    width: Math.min(320, measure.implicitWidth) + 2 * Theme.spaceSm + Theme.spaceXs
    height: label.height + Theme.spaceSm + 2
    radius: Theme.radiusMd
    visible: opacity > 0
    opacity: shown ? 1 : 0
    transform: Translate {
        y: root.shown ? 0 : -Theme.spaceXs

        Behavior on y {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.OutCubic
            }
        }
    }

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationFast
        }
    }

    Timer {
        id: delay

        interval: 450
        onTriggered: {
            label.text = Metrics.hoveredText;
            root.place();
            root.shown = true;
        }
    }

    Connections {
        target: Metrics

        function onHoveredTextChanged(): void {
            if (root.shown) {
                label.text = Metrics.hoveredText;
                root.place();
            }
        }
    }

    NexusLabel {
        id: measure

        visible: false
        text: label.text
        font.pixelSize: Theme.fontCaption
        wrapMode: Text.NoWrap
    }

    NexusLabel {
        id: label

        anchors.centerIn: parent
        width: parent.width - 2 * Theme.spaceSm - Theme.spaceXs
        font.pixelSize: Theme.fontCaption
        horizontalAlignment: lineCount > 1 ? Text.AlignLeft : Text.AlignHCenter
        maximumLineCount: 4
        elide: Text.ElideRight
        Accessible.ignored: true
    }
}
