import QtQuick
import QtQuick.Templates as T

// Choice from a longer list, shown as a menu. `options` is a list of
// { value, label } objects. The owner updates `currentValue` on `selected`.
T.AbstractButton {
    id: root

    property var options: []
    property var currentValue
    property string accessibleName

    readonly property int currentIndex: options.findIndex(option => option.value === currentValue)

    signal selected(var value)

    function openMenu(): void {
        menu.popup(root, 0, height + Theme.spaceXs);
    }

    implicitWidth: 220
    implicitHeight: Theme.controlHeight
    focusPolicy: Qt.StrongFocus
    text: currentIndex >= 0 ? options[currentIndex].label : ""
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    opacity: enabled ? 1 : 0.45
    onClicked: openMenu()

    Accessible.role: Accessible.ComboBox
    Accessible.name: accessibleName.length > 0 ? accessibleName + ", " + text : text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    Keys.onDownPressed: click()

    background: Rectangle {
        radius: Theme.radiusMd
        color: Qt.alpha(Theme.colors.surfaceHover, root.hovered ? 1 : 0.6)
        border.width: 1
        border.color: Theme.colors.controlBorder

        FocusRing {
            shown: root.visualFocus
        }
    }

    contentItem: Item {
        Text {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.right: arrow.left
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font: root.font
            color: Theme.colors.textPrimary
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }

        NexusSymbol {
            id: arrow

            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            name: "go-down-symbolic"
            size: 16
            color: Theme.colors.textSecondary
        }
    }

    NexusMenu {
        id: menu

        preferredWidth: Math.max(root.width, 220)
        entries: root.options.map((option, index) => ({
                    id: String(index),
                    label: option.label,
                    checked: index === root.currentIndex
                }))
        onTriggered: id => root.selected(root.options[Number(id)].value)
    }
}
