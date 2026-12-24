import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

// Settings of the mouse or the touchpad. Shows only what the device can do.
ConnectCard {
    id: root

    // From PointerDevices, with KWin's property names.
    required property var device

    readonly property bool canChooseProfile: device.supportsPointerAccelerationProfileFlat === true && device.supportsPointerAccelerationProfileAdaptive === true

    signal edited(string property, var value)

    visible: device.names !== undefined
    description: device.names?.join(", ") ?? ""

    SettingRow {
        Layout.fillWidth: true
        visible: root.device.supportsPointerAcceleration === true
        text: qsTr("Pointer speed")

        NexusLabel {
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: qsTr("Slow")
        }

        ServiceSlider {
            objectName: "pointerSpeed"
            Layout.fillWidth: true
            accessibleName: qsTr("Pointer speed")
            from: -1
            to: 1
            stepSize: 0.1
            serviceValue: root.device.pointerAcceleration ?? 0
            onEdited: value => root.edited("pointerAcceleration", value)
        }

        NexusLabel {
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: qsTr("Fast")
        }
    }

    SettingRow {
        Layout.fillWidth: true
        visible: root.canChooseProfile
        text: qsTr("Acceleration")
        description: root.device.pointerAccelerationProfileFlat ? qsTr("The pointer always moves as far as your hand.") : qsTr("Fast movements go further than slow ones.")

        SegmentedControl {
            objectName: "pointerProfile"
            accessibleName: qsTr("Acceleration")
            options: [
                {
                    value: 0,
                    label: qsTr("Adaptive")
                },
                {
                    value: 1,
                    label: qsTr("Constant")
                }
            ]
            currentValue: root.device.pointerAccelerationProfileFlat ? 1 : 0
            onSelected: value => root.edited(value === 1 ? "pointerAccelerationProfileFlat" : "pointerAccelerationProfileAdaptive", true)
        }
    }

    ToggleRow {
        visible: root.device.supportsNaturalScroll === true
        switchName: "naturalScroll"
        text: qsTr("Natural scrolling")
        description: qsTr("The content moves in the same direction as your fingers.")
        value: root.device.naturalScroll === true
        onEdited: on => root.edited("naturalScroll", on)
    }

    ToggleRow {
        visible: (root.device.tapFingerCount ?? 0) > 0
        switchName: "tapToClick"
        text: qsTr("Tap to click")
        description: qsTr("One finger is a click, two fingers are a right click.")
        value: root.device.tapToClick === true
        onEdited: on => root.edited("tapToClick", on)
    }

    ToggleRow {
        visible: root.device.supportsDisableWhileTyping === true
        switchName: "disableWhileTyping"
        text: qsTr("Pause while typing")
        description: qsTr("Avoids clicks with the palm of your hand.")
        value: root.device.disableWhileTyping === true
        onEdited: on => root.edited("disableWhileTyping", on)
    }

    ToggleRow {
        visible: root.device.supportsLeftHanded === true
        switchName: "leftHanded"
        text: qsTr("Left-handed")
        description: qsTr("Swaps the left and right buttons.")
        value: root.device.leftHanded === true
        onEdited: on => root.edited("leftHanded", on)
    }
}
