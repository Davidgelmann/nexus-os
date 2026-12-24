pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// Applications as a grid, with a row of the most used ones above it. One
// highlight glides to whatever the keyboard or the mouse selects.
FocusScope {
    id: root

    required property AppListModel model
    required property AppListModel mostUsedModel
    property bool showMostUsed: true
    property real progress: 1
    property string launching
    property bool menuOpen: false

    readonly property int columns: Math.max(3, Math.floor(width / 112))
    readonly property int cellWidth: Math.floor(width / columns)
    readonly property int cellHeight: 112
    readonly property int headingHeight: 28
    readonly property bool hasMostUsed: showMostUsed && mostUsedModel.count > 0
    readonly property real headerHeight: hasMostUsed ? 2 * headingHeight + cellHeight : 0

    // What is selected: a position in the most used row or in the grid.
    property bool inMostUsed: false
    property int index: 0
    // Counts changes of the models, which the calls below do not notice.
    property int revision: 0
    readonly property string selectedApp: revision < 0 ? "" : inMostUsed ? mostUsedModel.appIdAt(index) : model.appIdAt(index)
    property bool hovering: false
    property bool clearFocused: false
    readonly property bool selecting: activeFocus && !clearFocused
    property point lastMouse: Qt.point(-1, -1)

    signal launched(string app)
    signal menuRequested(string app, Item item, point position)
    signal leftAtTop

    function reset(): void {
        scroll.stop();
        root.inMostUsed = root.hasMostUsed;
        root.index = 0;
        root.hovering = false;
        root.lastMouse = Qt.point(-1, -1);
        view.positionViewAtBeginning();
    }

    // Takes the keyboard, starting at the first application.
    function enter(): void {
        if (root.model.count === 0)
            return;
        root.reset();
        root.forceActiveFocus(Qt.TabFocusReason);
    }

    // Shows another category sliding in from its side.
    function showChange(direction: int): void {
        root.reset();
        changeOffset.from = direction * Theme.spaceXl;
        change.restart();
    }

    function select(mostUsed: bool, index: int): void {
        root.inMostUsed = mostUsed;
        root.index = index;
        // The first rows also bring the headings into view.
        const top = highlight.targetY;
        const start = mostUsed || (root.hasMostUsed && index < root.columns && root.headerHeight + root.cellHeight <= view.height) ? view.originY : top;
        const end = Math.max(view.originY, view.originY + view.contentHeight - view.height);
        let target = view.contentY;
        if (start < target)
            target = start;
        else if (top + root.cellHeight > target + view.height)
            target = top + root.cellHeight - view.height;
        scroll.stop();
        scroll.to = Math.min(end, target);
        scroll.start();
    }

    function moveBy(columnOffset: int, rowOffset: int): void {
        const last = (root.inMostUsed ? root.mostUsedModel.count : root.model.count) - 1;
        const column = root.index % root.columns;
        if (columnOffset !== 0) {
            const target = root.index + columnOffset;
            if (root.inMostUsed && target > last)
                root.select(false, 0);
            else if (!root.inMostUsed && target < 0 && root.hasMostUsed)
                root.select(true, root.mostUsedModel.count - 1);
            else
                root.select(root.inMostUsed, Math.max(0, Math.min(last, target)));
        } else if (rowOffset > 0) {
            if (root.inMostUsed)
                root.select(false, Math.min(column, root.model.count - 1));
            else if (Math.floor(root.index / root.columns) < Math.floor(last / root.columns))
                root.select(false, Math.min(last, root.index + rowOffset * root.columns));
        } else if (root.inMostUsed || (root.index < root.columns && !root.hasMostUsed)) {
            root.leftAtTop();
        } else if (root.index < root.columns) {
            root.select(true, Math.min(column, root.mostUsedModel.count - 1));
        } else {
            root.select(false, Math.max(column, root.index + rowOffset * root.columns));
        }
    }

    function openMenu(): void {
        if (root.selectedApp !== "")
            root.menuRequested(root.selectedApp, highlight, Qt.point(highlight.width / 2, highlight.height / 2));
    }

    // Only a mouse that really moves selects. Content that slides under a
    // resting one must not.
    function followMouse(position: point, onScreen: point): void {
        const moved = root.lastMouse.x >= 0 && (onScreen.x !== root.lastMouse.x || onScreen.y !== root.lastMouse.y);
        root.lastMouse = onScreen;
        if (!moved || root.menuOpen)
            return;
        const place = view.mapToItem(view.contentItem, position);
        const column = Math.floor(place.x / root.cellWidth);
        const rowTop = root.headingHeight - root.headerHeight;
        root.hovering = false;
        if (place.y >= 0) {
            const target = view.indexAt(place.x, place.y);
            if (target < 0)
                return;
            root.inMostUsed = false;
            root.index = target;
        } else if (root.hasMostUsed && place.y >= rowTop && place.y < rowTop + root.cellHeight && column < root.mostUsedModel.count) {
            root.inMostUsed = true;
            root.index = column;
        } else {
            return;
        }
        root.hovering = true;
    }

    function revealOf(row: int, column: int): real {
        // Later tiles start later, but all of them end together.
        const delay = Math.min(0.6, 0.12 * row + 0.05 * column);
        return Math.max(0, (root.progress - delay) / (1 - delay));
    }

    objectName: "appGrid"
    activeFocusOnTab: true

    Accessible.role: Accessible.List
    Accessible.name: qsTr("Applications")

    onHasMostUsedChanged: root.reset()

    Keys.onLeftPressed: root.moveBy(-1, 0)
    Keys.onRightPressed: root.moveBy(1, 0)
    Keys.onUpPressed: root.moveBy(0, -1)
    Keys.onDownPressed: root.moveBy(0, 1)
    Keys.onReturnPressed: root.launched(root.selectedApp)
    Keys.onEnterPressed: root.launched(root.selectedApp)
    Keys.onMenuPressed: root.openMenu()
    Keys.onPressed: event => {
        const rows = Math.max(1, Math.floor(view.height / root.cellHeight));
        event.accepted = true;
        if (event.key === Qt.Key_Home)
            root.select(root.hasMostUsed, 0);
        else if (event.key === Qt.Key_End)
            root.select(false, Math.max(0, root.model.count - 1));
        else if (event.key === Qt.Key_PageDown)
            root.moveBy(0, rows);
        else if (event.key === Qt.Key_PageUp && !root.inMostUsed)
            root.moveBy(0, -rows);
        else if (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))
            root.openMenu();
        else
            event.accepted = false;
    }

    Connections {
        target: root.model

        function onModelReset(): void {
            root.index = 0;
            root.revision++;
        }
    }

    Connections {
        target: root.mostUsedModel

        function onModelReset(): void {
            root.index = 0;
            root.revision++;
        }
    }

    ParallelAnimation {
        id: change

        NumberAnimation {
            target: view
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            id: changeOffset

            target: offset
            property: "x"
            to: 0
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }

    GridView {
        id: view

        anchors.fill: parent
        clip: true
        cellWidth: root.cellWidth
        cellHeight: root.cellHeight
        model: root.model
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        cacheBuffer: 2 * root.cellHeight
        currentIndex: -1
        transform: Translate {
            id: offset
        }

        NumberAnimation {
            id: scroll

            target: view
            property: "contentY"
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }

        Rectangle {
            id: highlight

            readonly property real targetX: (root.index % root.columns) * root.cellWidth
            readonly property real targetY: root.inMostUsed ? root.headingHeight - root.headerHeight : Math.floor(root.index / root.columns) * root.cellHeight

            parent: view.contentItem
            x: targetX
            y: targetY
            width: root.cellWidth
            height: root.cellHeight
            radius: Theme.radiusLg
            color: Theme.colors.surfaceHover
            border.width: root.selecting ? 2 : 0
            border.color: Theme.colors.focus
            opacity: (root.selecting || root.hovering || root.menuOpen) && root.selectedApp !== "" ? 1 : 0

            Behavior on x {
                enabled: highlight.opacity > 0
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on y {
                enabled: highlight.opacity > 0
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationFast
                }
            }
        }

        header: Item {
            width: view.width
            height: root.headerHeight
            visible: root.hasMostUsed

            NexusLabel {
                id: mostUsedHeading

                x: Theme.spaceSm
                height: root.headingHeight
                verticalAlignment: Text.AlignVCenter
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                font.weight: Font.DemiBold
                text: qsTr("Used often")
            }

            QuietButton {
                objectName: "clearUsage"
                // Otherwise the grid would hand its focus back to this button.
                onActiveFocusChanged: {
                    root.clearFocused = activeFocus;
                    if (!activeFocus)
                        focus = false;
                }
                Keys.onPressed: event => {
                    event.accepted = false;
                    if ([Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down].includes(event.key))
                        focus = false;
                }
                anchors.right: parent.right
                height: root.headingHeight - Theme.spaceXs
                font.pixelSize: Theme.fontCaption
                text: qsTr("Clear")
                Accessible.description: qsTr("Forgets which applications you use often")
                onClicked: {
                    root.leftAtTop();
                    AppCatalog.clearUsage();
                }
            }

            Row {
                y: root.headingHeight

                Repeater {
                    model: root.mostUsedModel

                    AppTile {
                        id: usedTile

                        required property var model
                        required property int index

                        width: root.cellWidth
                        height: root.cellHeight
                        name: model.name
                        description: model.genericName
                        icon: model.icon
                        launching: root.launching === model.appId
                        reveal: root.revealOf(0, index)
                        onActivated: root.launched(model.appId)
                        onMenuRequested: position => {
                            root.inMostUsed = true;
                            root.index = usedTile.index;
                            root.menuRequested(model.appId, usedTile, position);
                        }
                    }
                }
            }

            NexusLabel {
                x: Theme.spaceSm
                anchors.bottom: parent.bottom
                height: root.headingHeight
                verticalAlignment: Text.AlignVCenter
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                font.weight: Font.DemiBold
                text: qsTr("All applications")
            }
        }

        delegate: AppTile {
            id: tile

            required property var model
            required property int index

            width: root.cellWidth
            height: root.cellHeight
            name: model.name
            description: model.genericName
            icon: model.icon
            launching: root.launching === model.appId
            reveal: root.revealOf(Math.floor(index / root.columns) + (root.hasMostUsed ? 1 : 0), index % root.columns)
            onActivated: root.launched(model.appId)
            onMenuRequested: position => {
                root.inMostUsed = false;
                root.index = tile.index;
                root.menuRequested(model.appId, tile, position);
            }
        }

        HoverHandler {
            onPointChanged: root.followMouse(point.position, point.scenePosition)
            onHoveredChanged: {
                if (!hovered && !root.menuOpen)
                    root.hovering = false;
            }
        }
    }

    Rectangle {
        anchors.right: parent.right
        y: view.visibleArea.yPosition * view.height
        width: 4
        height: view.visibleArea.heightRatio * view.height
        radius: 2
        color: Theme.colors.controlBorder
        opacity: view.visibleArea.heightRatio < 1 && (view.moving || scroll.running) ? 0.8 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: 2 * Theme.durationNormal
            }
        }
    }

    NexusLabel {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.spaceLg
        horizontalAlignment: Text.AlignHCenter
        visible: root.model.count === 0
        role: NexusLabel.Role.Secondary
        text: qsTr("No applications are installed.")
    }
}
