import QtQuick
import Nexus.UI

// Says what went wrong, for example that a program could not be started.
Rectangle {
    id: root

    property string text

    signal dismissed

    objectName: "messageBar"
    visible: text !== ""
    opacity: visible ? 1 : 0
    implicitHeight: Math.max(button.implicitHeight, label.implicitHeight) + 2 * Theme.spaceSm
    radius: Theme.radiusLg
    color: Theme.colors.background
    border.width: 1
    border.color: Theme.colors.controlBorder

    Accessible.role: Accessible.AlertMessage
    Accessible.name: text

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationNormal
        }
    }

    NexusLabel {
        id: label

        anchors.left: parent.left
        anchors.leftMargin: Theme.spaceMd
        anchors.right: button.left
        anchors.rightMargin: Theme.spaceSm
        anchors.verticalCenter: parent.verticalCenter
        maximumLineCount: 3
        elide: Text.ElideRight
        text: root.text
        Accessible.ignored: true
    }

    QuietButton {
        id: button

        anchors.right: parent.right
        anchors.rightMargin: Theme.spaceSm
        anchors.verticalCenter: parent.verticalCenter
        text: qsTr("Dismiss")
        onClicked: root.dismissed()
    }
}
