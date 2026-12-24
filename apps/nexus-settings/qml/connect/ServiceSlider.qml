import QtQuick
import Nexus.UI

// Slider for a value that a service owns. `edited` is only sent for what the
// person does, at most every 50 ms and always for the last position. Values
// from the service wait until the person is done, because reports of earlier
// positions would pull the handle back.
NexusSlider {
    id: root

    // Tells when a change was refused. Without it the value comes back shortly
    // after the person is done.
    property ServiceClient service: null
    property real serviceValue: 0

    readonly property bool held: pressed || settling.running
    property bool unsent: false

    signal edited(real value)

    function follow(): void {
        if (!held)
            value = serviceValue;
    }

    function send(): void {
        unsent = false;
        throttle.restart();
        edited(value);
    }

    stepSize: 0.05
    onServiceValueChanged: follow()
    // A smaller range has already cut the value.
    onToChanged: Qt.callLater(follow)
    onMoved: {
        settling.restart();
        if (throttle.running)
            unsent = true;
        else
            send();
    }
    onPressedChanged: {
        if (!pressed)
            settling.restart();
    }
    Component.onCompleted: follow()

    // Qt changes the value for an assistive tool without emitting `moved`.
    Accessible.onIncreaseAction: {
        increase();
        moved();
    }
    Accessible.onDecreaseAction: {
        decrease();
        moved();
    }

    Timer {
        id: throttle

        interval: 50
        onTriggered: {
            if (root.unsent)
                root.send();
        }
    }

    Timer {
        id: settling

        interval: 700
        onTriggered: root.follow()
    }

    Connections {
        target: root.service

        function onRefused(): void {
            settling.stop();
            root.follow();
        }
    }
}
