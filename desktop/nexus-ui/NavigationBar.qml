pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Page navigation. `items` is a list of { id, label } objects. The bar is
// vertical by default and horizontal when `compact` is set.
FocusScope {
    id: root

    property var items: []
    property string currentId
    property bool compact: false

    signal activated(string id)

    // Moves focus to the item `offset` places away and stops at both ends.
    function moveFocus(from: int, offset: int): void {
        const target = repeater.itemAt(from + offset);
        if (target)
            target.forceActiveFocus(Qt.TabFocusReason);
    }

    function focusCurrent(): void {
        moveFocus(items.findIndex(item => item.id === currentId), 0);
    }

    implicitWidth: grid.implicitWidth
    implicitHeight: grid.implicitHeight

    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Navigation")

    GridLayout {
        id: grid

        anchors.left: parent.left
        anchors.right: parent.right
        columns: root.compact ? Math.max(1, root.items.length) : 1
        rowSpacing: Theme.spaceXs
        columnSpacing: Theme.spaceXs

        Repeater {
            id: repeater

            model: root.items

            NavigationItem {
                id: item

                required property var modelData
                required property int index

                Layout.fillWidth: true
                text: modelData.label
                current: modelData.id === root.currentId
                onClicked: root.activated(modelData.id)

                Keys.onUpPressed: root.moveFocus(index, -1)
                Keys.onDownPressed: root.moveFocus(index, 1)
                Keys.onLeftPressed: root.moveFocus(index, -1)
                Keys.onRightPressed: root.moveFocus(index, 1)
            }
        }
    }
}
