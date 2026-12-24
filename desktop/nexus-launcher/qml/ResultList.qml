pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI
import Nexus.ShellKit

// Search results. Rows that stay glide to their new place while typing.
FocusScope {
    id: root

    required property SearchModel results
    property string launching
    property point lastMouse: Qt.point(-1, -1)

    signal activated(int row)
    signal menuRequested(string app, Item item, point position)

    function move(offset: int): void {
        if (list.count > 0)
            list.currentIndex = Math.max(0, Math.min(list.count - 1, list.currentIndex + offset));
    }

    function activateCurrent(): void {
        if (list.currentIndex >= 0)
            root.activated(list.currentIndex);
    }

    function openMenu(): void {
        const result = root.results.get(list.currentIndex);
        if (list.currentItem && result.kind === SearchModel.Application)
            root.menuRequested(result.target, list.currentItem, Qt.point(list.currentItem.height, list.currentItem.height / 2));
    }

    objectName: "resultList"
    activeFocusOnTab: true

    Accessible.role: Accessible.List
    Accessible.name: qsTr("Results")

    Keys.onUpPressed: root.move(-1)
    Keys.onDownPressed: root.move(1)
    Keys.onReturnPressed: root.activateCurrent()
    Keys.onEnterPressed: root.activateCurrent()
    Keys.onMenuPressed: root.openMenu()

    Connections {
        target: root.results

        function onQueryChanged(): void {
            list.currentIndex = root.results.bestRow;
            list.positionViewAtBeginning();
        }
    }

    ListView {
        id: list

        anchors.fill: parent
        clip: true
        model: root.results
        currentIndex: -1
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        highlightMoveDuration: Theme.durationFast
        highlightMoveVelocity: -1
        highlightResizeDuration: 0

        highlight: Rectangle {
            radius: Theme.radiusLg
            color: Theme.colors.accentSubtle
            border.width: root.activeFocus ? 2 : 0
            border.color: Theme.colors.focus
        }

        add: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.durationNormal
            }
        }
        move: Transition {
            NumberAnimation {
                properties: "x,y"
                duration: Theme.durationNormal
                easing.type: Easing.OutCubic
            }
            // An interrupted add would otherwise stay half transparent.
            NumberAnimation {
                property: "opacity"
                to: 1
                duration: Theme.durationNormal
            }
        }
        displaced: move

        delegate: Item {
            id: row

            required property int index
            required property int kind
            required property string target
            required property string title
            required property string subtitle
            required property string icon
            readonly property bool current: ListView.isCurrentItem
            readonly property string kindName: {
                switch (kind) {
                case SearchModel.Calculation:
                    return qsTr("Calculator");
                case SearchModel.Setting:
                    return qsTr("System settings");
                case SearchModel.WebSearch:
                    return qsTr("Web");
                default:
                    return qsTr("Application");
                }
            }

            width: ListView.view.width
            height: 56

            Accessible.role: Accessible.ListItem
            Accessible.name: row.title
            Accessible.description: row.subtitle === "" ? row.kindName : row.kindName + ", " + row.subtitle
            Accessible.selectable: true
            Accessible.selected: row.current
            Accessible.onPressAction: root.activated(row.index)

            MouseArea {
                id: mouse

                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: event => {
                    list.currentIndex = row.index;
                    if (event.button === Qt.LeftButton)
                        root.activated(row.index);
                    else if (row.kind === SearchModel.Application)
                        root.menuRequested(row.target, row, Qt.point(event.x, event.y));
                }
            }

            NexusIcon {
                id: image

                x: Theme.spaceMd
                anchors.verticalCenter: parent.verticalCenter
                name: row.icon === "" ? "application-x-executable" : row.icon
                size: 36
                scale: row.kind === SearchModel.Application && root.launching === row.target ? 1.18 : mouse.pressed ? 0.92 : 1

                Behavior on scale {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutBack
                        easing.overshoot: 2
                    }
                }
            }

            Column {
                anchors.left: image.right
                anchors.leftMargin: Theme.spaceMd
                anchors.right: kindLabel.left
                anchors.rightMargin: Theme.spaceMd
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                NexusLabel {
                    width: parent.width
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    font.weight: Font.Medium
                    text: row.title
                    Accessible.ignored: true
                }

                NexusLabel {
                    width: parent.width
                    visible: text !== ""
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    role: NexusLabel.Role.Secondary
                    font.pixelSize: Theme.fontCaption
                    text: row.subtitle
                    Accessible.ignored: true
                }
            }

            NexusLabel {
                id: kindLabel

                anchors.right: parent.right
                anchors.rightMargin: Theme.spaceMd
                anchors.verticalCenter: parent.verticalCenter
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.NoWrap
                text: row.kindName
                Accessible.ignored: true
            }
        }

        HoverHandler {
            // Only a mouse that really moves selects, see AppGrid.
            onPointChanged: {
                const position = point.position;
                const onScreen = point.scenePosition;
                const moved = root.lastMouse.x >= 0 && (onScreen.x !== root.lastMouse.x || onScreen.y !== root.lastMouse.y);
                root.lastMouse = onScreen;
                const target = moved ? list.indexAt(position.x + list.contentX, position.y + list.contentY) : -1;
                if (target >= 0)
                    list.currentIndex = target;
            }
        }
    }
}
