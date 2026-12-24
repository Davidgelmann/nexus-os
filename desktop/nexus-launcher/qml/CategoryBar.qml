pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// Filter for the grid: all applications or one main category. One pill glides
// to the selected name.
FocusScope {
    id: root

    // { id, label } objects.
    property var categories: []
    property string current

    // `direction` is 1 for a category further right, -1 for one further left.
    signal selected(int direction)

    readonly property var entries: [
        {
            id: "",
            label: qsTr("All")
        }
    ].concat(categories)

    function select(id: string): void {
        const target = Math.max(0, root.entries.findIndex(entry => entry.id === id));
        const direction = Math.sign(target - list.currentIndex);
        list.currentIndex = target;
        root.current = root.entries[target].id;
        if (direction !== 0)
            root.selected(direction);
    }

    function move(offset: int): void {
        const target = root.entries[list.currentIndex + offset];
        if (target)
            root.select(target.id);
    }

    objectName: "categoryBar"
    implicitHeight: 36
    activeFocusOnTab: true

    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Categories")

    // An uninstalled application can take its category with it.
    onEntriesChanged: Qt.callLater(root.select, root.current)

    Keys.onLeftPressed: root.move(-1)
    Keys.onRightPressed: root.move(1)

    ListView {
        id: list

        anchors.fill: parent
        orientation: ListView.Horizontal
        clip: contentWidth > width
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        model: root.entries
        highlightMoveDuration: Theme.durationNormal
        highlightResizeDuration: Theme.durationNormal
        highlightMoveVelocity: -1
        highlightResizeVelocity: -1
        preferredHighlightBegin: Theme.spaceXl
        preferredHighlightEnd: width - Theme.spaceXl
        highlightRangeMode: ListView.ApplyRange

        highlight: Rectangle {
            radius: Theme.radiusMd
            color: Theme.colors.accentSubtle
            border.width: root.activeFocus ? 2 : 0
            border.color: Theme.colors.focus
        }

        delegate: Item {
            id: chip

            required property var modelData
            required property int index
            readonly property bool current: ListView.isCurrentItem

            width: label.implicitWidth + 2 * 10
            height: list.height

            Accessible.role: Accessible.PageTab
            Accessible.name: chip.modelData.label
            Accessible.selected: chip.current
            Accessible.onPressAction: root.select(chip.modelData.id)

            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusMd
                color: Theme.colors.surfaceHover
                opacity: hover.hovered && !chip.current ? 1 : 0

                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationFast
                    }
                }
            }

            NexusLabel {
                id: label

                anchors.centerIn: parent
                text: chip.modelData.label
                wrapMode: Text.NoWrap
                color: chip.current ? Theme.colors.accent : Theme.colors.textSecondary
                font.weight: Font.Medium
                Accessible.ignored: true

                Behavior on color {
                    ColorAnimation {
                        duration: Theme.durationNormal
                    }
                }
            }

            HoverHandler {
                id: hover
            }

            TapHandler {
                onTapped: root.select(chip.modelData.id)
            }
        }
    }
}
