import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Message inside a page, for errors and for states that need attention. Hidden
// while `text` is empty. Children go to the end of the row.
Item {
    id: root

    property string text
    property bool error: false
    property bool dismissible: true
    default property alias actions: row.data

    signal dismissed

    visible: text.length > 0
    implicitWidth: 240
    implicitHeight: visible ? layout.implicitHeight + 2 * Theme.spaceSm : 0

    Accessible.role: Accessible.AlertMessage
    Accessible.name: text

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusMd
        color: Theme.colors.surface
        border.width: 1
        border.color: root.error ? Theme.colors.danger : Theme.colors.border
    }

    RowLayout {
        id: layout

        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: Theme.spaceSm
        spacing: 12

        NexusSymbol {
            name: root.error ? "dialog-warning-symbolic" : "dialog-information-symbolic"
            color: root.error ? Theme.colors.danger : Theme.colors.accent
        }

        NexusLabel {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceSm
            Layout.bottomMargin: Theme.spaceSm
            text: root.text
        }

        RowLayout {
            id: row

            spacing: Theme.spaceSm
        }

        NexusIconButton {
            visible: root.dismissible
            symbol: "window-close-symbolic"
            text: qsTr("Dismiss")
            onClicked: root.dismissed()
        }
    }
}
