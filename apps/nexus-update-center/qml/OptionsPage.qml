import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

NexusPage {
    id: root

    required property UpdateOptions options
    required property SystemStatus systemStatus

    title: qsTr("Options")

    NexusCard {
        Layout.fillWidth: true

        SwitchRow {
            Layout.fillWidth: true
            text: qsTr("Check for updates automatically")
            description: qsTr("When Update Center starts and the last check is older than a day.")
            switchName: "automaticCheck"
            checked: root.options.automaticCheck
            onToggled: checked => root.options.automaticCheck = checked
        }
    }

    NexusCard {
        Layout.fillWidth: true

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs

            NexusLabel {
                Layout.fillWidth: true
                role: NexusLabel.Role.Heading
                text: qsTr("What the system does itself")
            }

            NexusLabel {
                Layout.fillWidth: true
                role: NexusLabel.Role.Secondary
                text: qsTr("Shown for information. An administrator can change it in the system's configuration.")
            }
        }

        SettingRow {
            Layout.fillWidth: true
            text: qsTr("Unattended upgrades")
            description: qsTr("Ubuntu's own service, which normally installs security updates in the background.")

            NexusLabel {
                objectName: "unattended"
                wrapMode: Text.NoWrap
                font.weight: Font.DemiBold
                text: {
                    switch (root.systemStatus.unattended) {
                    case SystemStatus.On:
                        return qsTr("On");
                    case SystemStatus.Off:
                        return qsTr("Off");
                    case SystemStatus.NotInstalled:
                        return qsTr("Not installed");
                    default:
                        return qsTr("Unknown");
                    }
                }
            }
        }

        SettingRow {
            Layout.fillWidth: true
            text: qsTr("Last installation during a restart")
            description: root.systemStatus.offlineTime === 0 ? qsTr("The system has no record of one.") : [Phrases.moment(root.systemStatus.offlineTime), root.systemStatus.offlineSucceeded ? "" : root.systemStatus.offlineError].filter(text => text.length > 0).join(" · ")

            NexusLabel {
                objectName: "offlineResult"
                visible: root.systemStatus.offlineTime > 0
                wrapMode: Text.NoWrap
                font.weight: Font.DemiBold
                color: root.systemStatus.offlineSucceeded ? Theme.colors.textPrimary : Theme.colors.danger
                text: root.systemStatus.offlineSucceeded ? qsTr("Worked") : qsTr("Failed")
            }
        }
    }
}
