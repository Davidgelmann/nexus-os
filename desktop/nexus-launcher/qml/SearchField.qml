import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// The search field, with a magnifier in front and a button to clear it.
T.TextField {
    id: root

    objectName: "searchField"
    implicitHeight: 52
    leftPadding: 52
    rightPadding: 52
    verticalAlignment: TextInput.AlignVCenter
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontHeading
    color: Theme.colors.textPrimary
    selectionColor: Theme.colors.accent
    selectedTextColor: Theme.colors.onAccent
    selectByMouse: true
    maximumLength: 500
    inputMethodHints: Qt.ImhNoPredictiveText

    Accessible.role: Accessible.EditableText
    Accessible.name: qsTr("Search")
    Accessible.description: placeholder.text

    background: Rectangle {
        radius: Theme.radiusLg
        color: Theme.colors.background
        border.width: root.activeFocus ? 2 : 1
        border.color: root.activeFocus ? Theme.colors.focus : Theme.colors.controlBorder

        Behavior on border.color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }
    }

    // A magnifier. Icons from the theme do not follow the dark mode.
    Item {
        x: Theme.spaceMd + 2
        anchors.verticalCenter: parent.verticalCenter
        width: 20
        height: 20

        Rectangle {
            width: 15
            height: 15
            radius: 7.5
            color: "transparent"
            border.width: 2
            border.color: Theme.colors.textSecondary
        }

        Rectangle {
            x: 11
            y: 14.5
            width: 8
            height: 2
            radius: 1
            rotation: 45
            color: Theme.colors.textSecondary
        }
    }

    NexusLabel {
        id: placeholder

        anchors.fill: parent
        anchors.leftMargin: root.leftPadding
        anchors.rightMargin: root.rightPadding
        verticalAlignment: Text.AlignVCenter
        role: NexusLabel.Role.Secondary
        font.pixelSize: root.font.pixelSize
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
        text: qsTr("Search or calculate")
        opacity: root.length === 0 && root.preeditText === "" ? 1 : 0
        Accessible.ignored: true

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
    }

    T.AbstractButton {
        id: clearButton

        objectName: "clearSearch"
        anchors.right: parent.right
        anchors.rightMargin: Theme.spaceSm
        anchors.verticalCenter: parent.verticalCenter
        width: 36
        height: 36
        focusPolicy: Qt.NoFocus
        opacity: root.length > 0 ? 1 : 0
        scale: root.length > 0 ? (pressed ? 0.9 : 1) : 0.6
        visible: opacity > 0
        text: qsTr("Clear search")
        onClicked: root.clear()

        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: click()

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationFast
                easing.type: Easing.OutCubic
            }
        }

        background: Rectangle {
            radius: Theme.radiusMd
            color: clearButton.hovered ? Theme.colors.surfaceHover : "transparent"
        }

        contentItem: Item {
            Rectangle {
                anchors.centerIn: parent
                width: 16
                height: 2
                radius: 1
                rotation: 45
                color: Theme.colors.textSecondary
            }

            Rectangle {
                anchors.centerIn: parent
                width: 16
                height: 2
                radius: 1
                rotation: -45
                color: Theme.colors.textSecondary
            }
        }
    }
}
