import QtQuick
import Nexus.UI
import Nexus.ShellKit

// One notification on the desktop. It counts its own time, and goes away with
// a swipe to either side.
NotificationItem {
    id: root

    required property int key

    // The time stands still, for example while the pointer is on a toast.
    property bool hold: false
    // Others wait for a place, so a running job moves to the history.
    property bool crowded: false

    readonly property int lifetime: {
        if (running)
            return crowded ? NotificationCenter.defaultTimeout : 0;
        if (critical || timeout === 0)
            return 0;
        return timeout < 0 ? NotificationCenter.defaultTimeout : Math.max(timeout, 1000);
    }

    property real offset: 0
    readonly property real swipeOpacity: 1 - Math.min(1, Math.abs(offset) / width)

    function leave(direction: int): void {
        flight.to = direction * (width + Theme.spaceLg);
        flight.start();
    }

    entries: NotificationCenter.popups
    height: implicitHeight
    transform: Translate {
        x: root.offset
    }

    Behavior on height {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }

    Component.onCompleted: {
        entries.holdTimeout(index);
        root.Accessible.announce([appName, summary, spoken].filter(part => part !== "").join(". "), critical ? Accessible.Assertive : Accessible.Polite);
    }
    // The application replaced the text: the time starts again.
    onTimeChanged: {
        entries.holdTimeout(index);
        if (clock.running)
            clock.restart();
    }

    Timer {
        id: clock

        interval: Math.max(1, root.lifetime)
        running: root.lifetime > 0 && !root.hold && !root.replying && !drag.active && !flight.running
        onTriggered: root.running ? root.entries.dismiss(root.index) : root.entries.expire(root.index)
    }

    ShellSurface {
        z: -1
        anchors.fill: parent
        input: true
        opacity: root.swipeOpacity
    }

    // Covers the text, so the buttons above it still work.
    TapHandler {
        enabled: root.defaultAction || root.result.toString() !== ""
        onTapped: root.activate()
    }

    HoverHandler {
        enabled: root.defaultAction
        cursorShape: Qt.PointingHandCursor
    }

    DragHandler {
        id: drag

        property double lastMove: 0

        target: null
        yAxis.enabled: false
        onActiveTranslationChanged: {
            if (active) {
                root.offset = activeTranslation.x;
                lastMove = Date.now();
            }
        }
        onActiveChanged: {
            if (active) {
                flight.stop();
                spring.stop();
                return;
            }
            // The speed is an old one if the pointer rested before the release.
            const speed = Date.now() - lastMove < 80 ? centroid.velocity.x : 0;
            const thrown = Math.abs(speed) > 600 && speed * root.offset > 0;
            if (thrown || Math.abs(root.offset) > root.width / 3)
                root.leave(root.offset > 0 ? 1 : -1);
            else
                spring.start();
        }
    }

    NumberAnimation {
        id: spring

        target: root
        property: "offset"
        to: 0
        duration: Theme.durationNormal * 2
        easing.type: Easing.OutBack
        easing.overshoot: 1.4
    }

    NumberAnimation {
        id: flight

        target: root
        property: "offset"
        duration: Theme.durationNormal
        easing.type: Easing.OutCubic
        onFinished: root.entries.close(root.index)
    }
}
