pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.UI

StepPage {
    id: root

    property var places: []
    property bool saveFailed: false

    signal placeRequested(string desktopId)

    symbol: "checkmark-symbolic"
    heading: qsTr("You are ready")
    text: places.length > 0 ? qsTr("A few places to go from here.") : qsTr("Close this window and enjoy NEXUS OS.")

    GridLayout {
        Layout.fillWidth: true
        visible: root.places.length > 0
        columns: root.width < 500 ? 1 : 3
        columnSpacing: Theme.spaceSm
        rowSpacing: Theme.spaceSm
        uniformCellWidths: true

        Repeater {
            model: root.places

            AppTile {
                required property var modelData

                objectName: "place" + modelData.id
                Layout.fillWidth: true
                Layout.fillHeight: true
                wide: root.width < 500
                iconName: modelData.icon
                text: modelData.name
                description: modelData.text
                onClicked: root.placeRequested(modelData.id)
            }
        }
    }

    NexusSwitch {
        objectName: "showAtLogin"
        Layout.fillWidth: true
        Layout.topMargin: Theme.spaceSm
        text: qsTr("Show at login")
        checked: Setup.showAtLogin
        onToggled: {
            root.saveFailed = !Setup.setShowAtLogin(checked);
            if (root.saveFailed)
                checked = Qt.binding(() => Setup.showAtLogin);
        }
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.saveFailed ? qsTr("Your choice could not be saved, so Welcome may open again. Check that your home folder is writable and not full.") : ""
        onDismissed: root.saveFailed = false
    }
}
