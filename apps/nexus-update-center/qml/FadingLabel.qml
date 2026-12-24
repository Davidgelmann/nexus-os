import QtQuick
import Nexus.UI

// Label that fades between two texts instead of switching at once.
NexusLabel {
    id: root

    Behavior on text {
        SequentialAnimation {
            NumberAnimation {
                target: root
                property: "opacity"
                to: 0
                duration: Theme.durationFast
            }
            PropertyAction {}
            NumberAnimation {
                target: root
                property: "opacity"
                to: 1
                duration: Theme.durationNormal
            }
        }
    }
}
