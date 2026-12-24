import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.ShellKit
import Nexus.AppKit
import Nexus.System
import Nexus.Settings

NexusPage {
    id: root

    property string error
    // The service knows the graphics card and gives better names.
    readonly property var summary: hardware.values.Summary ?? {}
    readonly property string graphics: (hardware.values.Devices ?? []).filter(device => device.class === "gpu").map(device => (device.vendor + " " + device.model).trim()).join("\n")

    objectName: "aboutPage"
    title: qsTr("About")

    SystemInformation {
        id: system
    }

    HostSettings {
        id: host

        onFailed: message => root.error = message
    }

    NexusService {
        id: hardware

        service: "Hardware"
    }

    Connections {
        target: AppLauncher

        function onFailed(message: string): void {
            root.error = message;
        }
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.error
        onDismissed: root.error = ""
    }

    NexusCard {
        Layout.fillWidth: true

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Title
            text: "NEXUS OS"
        }

        InfoRow {
            name: qsTr("Version")
            value: system.version
        }

        InfoRow {
            name: qsTr("Based on")
            value: system.base
        }

        InfoRow {
            name: qsTr("Kernel")
            value: root.summary.kernel || system.kernel
        }

        InfoRow {
            name: qsTr("Qt")
            value: system.qtVersion
        }

        InfoRow {
            name: qsTr("KDE Frameworks")
            value: system.frameworksVersion
        }
    }

    ConnectCard {
        title: qsTr("This computer")

        SettingRow {
            Layout.fillWidth: true
            text: qsTr("Name")
            description: host.unavailable ? qsTr("The system's name service does not answer, so the name cannot be changed.") : host.name

            NexusButton {
                objectName: "renameComputer"
                visible: host.ready
                enabled: !host.busy
                text: qsTr("Rename…")
                onClicked: {
                    nameField.text = host.name;
                    renameDialog.show();
                }
            }
        }

        InfoRow {
            name: qsTr("Model")
            value: [root.summary.vendor, root.summary.model].filter(part => part).join(" ")
        }

        InfoRow {
            name: qsTr("Processor")
            value: root.summary.cpuModel || system.processor
        }

        InfoRow {
            name: qsTr("Memory")
            value: root.summary.memoryBytes ? system.formatBytes(root.summary.memoryBytes) : system.memory
        }

        InfoRow {
            name: qsTr("Graphics")
            value: root.graphics.length > 0 ? root.graphics : hardware.ready ? qsTr("No graphics card found") : qsTr("Not known, because the NEXUS hardware service is not running")
        }
    }

    ConnectCard {
        title: qsTr("Licence")

        SettingRow {
            Layout.fillWidth: true
            text: qsTr("NEXUS OS is free software under the GNU General Public License, version 3 or later.")
            description: qsTr("You may use, study, change and share it. It comes without warranty. Other programs in the system have their own licences.")

            NexusButton {
                visible: system.license.toString().length > 0
                text: qsTr("Read")
                Accessible.name: qsTr("Read the licence")
                onClicked: AppLauncher.openUrl(system.license)
            }
        }
    }

    NexusDialog {
        id: renameDialog

        title: qsTr("Rename this computer")
        text: qsTr("Other devices in your network see this name.")
        confirmText: qsTr("Rename")
        confirmEnabled: host.isValidName(nameField.text)
        onAccepted: host.setName(nameField.text)

        NexusTextField {
            id: nameField

            objectName: "computerName"
            Layout.fillWidth: true
            placeholderText: qsTr("Name")
            maximumLength: 63
            invalid: text.length > 0 && !host.isValidName(text)
            onAccepted: renameDialog.accept()
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: qsTr("Letters from a to z, digits and hyphens. No hyphen at the start or end.")
        }
    }
}
