pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

StepPage {
    id: root

    // { id, name, icon, text } of installed applications.
    property var places: []

    signal placeRequested(string desktopId)

    symbol: "input-keyboard-symbolic"
    heading: qsTr("Good to know")
    text: qsTr("These keys work in all NEXUS applications except the Terminal.")

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        ShortcutRow {
            Layout.fillWidth: true
            keys: [qsTr("Tab")]
            text: qsTr("Go to the next control. A ring shows where you are.")
        }

        ShortcutRow {
            Layout.fillWidth: true
            keys: [qsTr("Ctrl"), "Q"]
            text: qsTr("Close the application.")
        }

        ShortcutRow {
            Layout.fillWidth: true
            keys: [qsTr("Ctrl"), "1"]
            text: qsTr("Open the first section of Settings, and so on up to 9.")
        }
    }

    GridLayout {
        Layout.fillWidth: true
        Layout.topMargin: Theme.spaceSm
        visible: root.places.length > 0
        columns: root.width < 560 ? 1 : 2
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
                wide: true
                iconName: modelData.icon
                text: modelData.name
                description: modelData.text
                onClicked: root.placeRequested(modelData.id)
            }
        }
    }
}
