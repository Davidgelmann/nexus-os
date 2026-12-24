import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Network device that opens to show its addresses.
ColumnLayout {
    id: root

    property string symbol
    property string name
    property string status
    property string hardwareAddress
    property var addresses: []
    property bool expanded: false

    Layout.fillWidth: true
    spacing: 0

    NexusListItem {
        objectName: "deviceHeader"
        Layout.fillWidth: true
        Layout.leftMargin: -12
        Layout.rightMargin: -12
        symbol: root.symbol
        text: root.name
        subtitle: root.status
        Accessible.role: Accessible.Button
        Accessible.description: root.expanded ? qsTr("Details are shown") : qsTr("Shows details")
        onClicked: root.expanded = !root.expanded

        NexusSymbol {
            name: "go-down-symbolic"
            size: 16
            color: Theme.colors.textSecondary
            rotation: root.expanded ? 180 : 0

            Behavior on rotation {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Theme.easeGlide
                }
            }
        }
    }

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: root.expanded ? details.implicitHeight + Theme.spaceMd : 0
        visible: root.expanded || height > 0
        opacity: root.expanded ? 1 : 0
        clip: true

        Behavior on Layout.preferredHeight {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }

        GridLayout {
            id: details

            x: 34
            y: Theme.spaceSm
            width: parent.width - x
            columns: width < 320 ? 1 : 2
            columnSpacing: Theme.spaceLg
            rowSpacing: Theme.spaceXs

            NexusLabel {
                Layout.alignment: Qt.AlignTop
                role: NexusLabel.Role.Secondary
                text: qsTr("IP addresses")
            }

            NexusLabel {
                objectName: "deviceAddresses"
                Layout.fillWidth: true
                text: root.addresses.length > 0 ? root.addresses.join("\n") : qsTr("None")
            }

            NexusLabel {
                Layout.alignment: Qt.AlignTop
                role: NexusLabel.Role.Secondary
                text: qsTr("Hardware address")
            }

            NexusLabel {
                Layout.fillWidth: true
                text: root.hardwareAddress.length > 0 ? root.hardwareAddress : qsTr("None")
            }
        }
    }
}
