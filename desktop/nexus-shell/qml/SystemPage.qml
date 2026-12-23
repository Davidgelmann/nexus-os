import QtQuick
import QtQuick.Layouts
import Nexus.UI

NexusPage {
    id: root

    title: qsTr("System")

    NexusCard {
        Layout.fillWidth: true

        InfoRow {
            Layout.fillWidth: true
            label: qsTr("Operating system")
            value: SystemInfo.osName
        }

        InfoRow {
            Layout.fillWidth: true
            label: qsTr("Kernel")
            value: SystemInfo.kernelVersion
        }

        InfoRow {
            Layout.fillWidth: true
            label: qsTr("Processor type")
            value: SystemInfo.architecture
        }

        InfoRow {
            Layout.fillWidth: true
            label: qsTr("Memory")
            value: SystemInfo.memoryTotalBytes > 0 ? Qt.locale().formattedDataSize(SystemInfo.memoryTotalBytes) : ""
        }

        InfoRow {
            Layout.fillWidth: true
            label: qsTr("Display platform")
            value: SystemInfo.displayPlatform
        }

        InfoRow {
            Layout.fillWidth: true
            label: qsTr("Qt version")
            value: SystemInfo.qtVersion
        }
    }
}
