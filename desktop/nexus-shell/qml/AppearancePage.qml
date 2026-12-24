import QtQuick
import QtQuick.Layouts
import Nexus.UI

NexusPage {
    id: root

    title: qsTr("Appearance")

    NexusCard {
        Layout.fillWidth: true

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Heading
            text: qsTr("Color mode")
        }

        SegmentedControl {
            objectName: "colorMode"
            Layout.fillWidth: true
            Layout.maximumWidth: 420
            accessibleName: qsTr("Color mode")
            currentValue: AppearanceSettings.colorMode
            options: [
                {
                    value: AppearanceSettings.System,
                    label: qsTr("System")
                },
                {
                    value: AppearanceSettings.Light,
                    label: qsTr("Light")
                },
                {
                    value: AppearanceSettings.Dark,
                    label: qsTr("Dark")
                }
            ]
            onSelected: value => AppearanceSettings.colorMode = value
        }
    }

    NexusCard {
        Layout.fillWidth: true

        NexusSwitch {
            objectName: "reducedMotion"
            Layout.fillWidth: true
            text: qsTr("Reduce motion")
            checked: AppearanceSettings.reducedMotion
            onToggled: AppearanceSettings.reducedMotion = checked
        }

        NexusSwitch {
            objectName: "reducedTransparency"
            Layout.fillWidth: true
            text: qsTr("Reduce transparency")
            checked: AppearanceSettings.reducedTransparency
            onToggled: AppearanceSettings.reducedTransparency = checked
        }
    }
}
