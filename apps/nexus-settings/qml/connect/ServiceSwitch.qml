import QtQuick
import Nexus.UI
import Nexus.System

// Switch for a value that a service owns. It moves at once when it is used and
// goes back if the service does not take the change.
NexusSwitch {
    id: root

    required property NexusService service
    property bool serviceValue: false

    signal edited(bool on)

    function follow(): void {
        waiting.stop();
        checked = serviceValue;
    }

    onServiceValueChanged: follow()
    onToggled: {
        waiting.restart();
        edited(checked);
    }
    Component.onCompleted: follow()

    Keys.onReturnPressed: toggleByUser()
    Keys.onEnterPressed: toggleByUser()

    Timer {
        id: waiting

        interval: 4000
        onTriggered: root.follow()
    }

    Connections {
        target: root.service

        function onFailed(): void {
            root.follow();
        }
    }
}
