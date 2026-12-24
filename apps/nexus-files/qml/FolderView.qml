pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// The files of a folder as a grid or a list, with selection by mouse and
// keyboard. Actions on files are sent as `command`, see Main.qml.
FocusScope {
    id: root

    required property FolderModel folder
    property bool grid: true

    readonly property Flickable view: grid ? gridView : listView
    readonly property int columns: grid ? gridView.columns : 1
    // The mouse does not need the focus frame.
    property bool keyboardUsed: false
    property string typed
    // A folder that is being read appears at once.
    readonly property bool moving: !folder.loading && !Theme.reducedMotion

    signal activated(int row)
    signal command(string id)
    // Row -1 is the background.
    signal menuRequested(int row, real x, real y)
    signal sortRequested(int key)

    function reveal(row: int): void {
        if (row < 0)
            return;
        if (grid)
            gridView.positionViewAtIndex(row, GridView.Contain);
        else
            listView.positionViewAtIndex(row, ListView.Contain);
    }

    function press(row: int, modifiers: int, menu: bool): void {
        forceActiveFocus(Qt.MouseFocusReason);
        keyboardUsed = false;
        typed = "";
        if (menu) {
            // The menu is for the whole selection if the click was on it.
            if (folder.selectedRows().indexOf(row) < 0)
                folder.select(row);
            else
                folder.setCurrentRow(row);
        } else if (modifiers & Qt.ShiftModifier) {
            folder.selectTo(row, (modifiers & Qt.ControlModifier) !== 0);
        } else if (modifiers & Qt.ControlModifier) {
            folder.toggle(row);
        } else if (folder.selectedRows().indexOf(row) < 0) {
            folder.select(row);
        }
    }

    function moveTo(row: int, modifiers: int): void {
        const target = Math.max(0, Math.min(folder.count - 1, row));
        if (folder.count === 0)
            return;
        if (modifiers & Qt.ShiftModifier)
            folder.selectTo(target, (modifiers & Qt.ControlModifier) !== 0);
        else if (modifiers & Qt.ControlModifier)
            folder.setCurrentRow(target);
        else
            folder.select(target);
        reveal(target);
    }

    function move(offset: int, modifiers: int): void {
        const row = folder.currentRow;
        // The first key press selects the first file.
        if (row < 0) {
            moveTo(0, modifiers);
            return;
        }
        const target = row + offset;
        // Up in the first row and down in the last one stay in their column.
        if (Math.abs(offset) === columns && columns > 1 && (target < 0 || target >= folder.count)) {
            const lastRow = Math.floor((folder.count - 1) / columns);
            if (offset > 0 && Math.floor(row / columns) < lastRow)
                moveTo(folder.count - 1, modifiers);
            return;
        }
        moveTo(target, modifiers);
    }

    function typeAhead(text: string): void {
        const first = typed.length === 0;
        typed += text;
        typing.restart();
        // The first letter goes on to the next match, more letters refine it.
        let row = folder.findPrefix(typed, folder.currentRow + (first ? 1 : 0));
        if (row < 0 && typed.split("").every(letter => letter === typed[0]))
            row = folder.findPrefix(typed[0], folder.currentRow + 1);
        if (row >= 0) {
            folder.select(row);
            reveal(row);
        }
    }

    function openMenuAtCurrent(): void {
        const row = folder.selectedCount > 0 ? folder.currentRow : -1;
        const item = row < 0 ? null : grid ? gridView.itemAtIndex(row) : listView.itemAtIndex(row);
        if (item) {
            const place = item.mapToItem(root, Math.min(item.width, 80) / 2, item.height / 2);
            menuRequested(row, place.x, place.y);
        } else {
            menuRequested(-1, Theme.spaceLg, Theme.spaceLg);
        }
    }

    Accessible.role: Accessible.List
    Accessible.name: qsTr("Files")

    Keys.onPressed: event => {
        const control = (event.modifiers & Qt.ControlModifier) !== 0;
        const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
        const alt = (event.modifiers & (Qt.AltModifier | Qt.MetaModifier)) !== 0;
        if (alt)
            return;
        keyboardUsed = true;
        event.accepted = true;
        const page = Math.max(1, Math.floor(view.height / (grid ? gridView.cellHeight : listView.rowHeight)) - 1);
        switch (event.key) {
        case Qt.Key_Left:
            move(grid ? -1 : 0, event.modifiers);
            return;
        case Qt.Key_Right:
            move(grid ? 1 : 0, event.modifiers);
            return;
        case Qt.Key_Up:
            move(-columns, event.modifiers);
            return;
        case Qt.Key_Down:
            move(columns, event.modifiers);
            return;
        case Qt.Key_Home:
            moveTo(0, event.modifiers);
            return;
        case Qt.Key_End:
            moveTo(folder.count - 1, event.modifiers);
            return;
        case Qt.Key_PageUp:
            moveTo(folder.currentRow - page * columns, event.modifiers);
            return;
        case Qt.Key_PageDown:
            moveTo(folder.currentRow + page * columns, event.modifiers);
            return;
        case Qt.Key_Return:
        case Qt.Key_Enter:
            command("open");
            return;
        case Qt.Key_Backspace:
            command("up");
            return;
        case Qt.Key_F2:
            command("rename");
            return;
        case Qt.Key_Delete:
            command(shift ? "delete" : "trash");
            return;
        case Qt.Key_Menu:
            openMenuAtCurrent();
            return;
        case Qt.Key_F10:
            if (shift) {
                openMenuAtCurrent();
                return;
            }
            break;
        case Qt.Key_Escape:
            folder.clearSelection();
            command("escape");
            return;
        case Qt.Key_Space:
            if (typed.length === 0) {
                if (folder.currentRow >= 0)
                    folder.toggle(folder.currentRow);
                return;
            }
            break;
        }
        if (event.matches(StandardKey.SelectAll)) {
            folder.selectAll();
        } else if (event.matches(StandardKey.Copy)) {
            command("copy");
        } else if (event.matches(StandardKey.Cut)) {
            command("cut");
        } else if (event.matches(StandardKey.Paste)) {
            command("paste");
        } else if (!control && event.text.length > 0 && event.text >= " ") {
            typeAhead(event.text);
        } else {
            event.accepted = false;
        }
    }

    Timer {
        id: typing

        interval: 1000
        onTriggered: root.typed = ""
    }

    Connections {
        target: root.folder

        function onUrlChanged(): void {
            root.typed = "";
            arrival.restart();
        }

        function onCurrentRowSet(): void {
            // Later, because the view has not seen new rows yet.
            Qt.callLater(root.reveal, root.folder.currentRow);
        }
    }

    // A new folder fades in and rises a little.
    ParallelAnimation {
        id: arrival

        NumberAnimation {
            target: files
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.durationNormal
        }

        NumberAnimation {
            target: files
            property: "y"
            from: 14
            to: 0
            duration: Theme.durationSlow
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }
    }

    Item {
        id: files

        width: root.width
        height: root.height

        GridView {
            id: gridView

            readonly property int columns: Math.max(1, Math.floor(width / cellWidth))

            function rowsIn(area: rect): list<int> {
                const rows = [];
                const firstColumn = Math.max(0, Math.floor(area.x / cellWidth));
                const lastColumn = Math.min(columns - 1, Math.floor((area.x + area.width) / cellWidth));
                const firstLine = Math.max(0, Math.floor(area.y / cellHeight));
                const lastLine = Math.floor((area.y + area.height) / cellHeight);
                for (let line = firstLine; line <= lastLine; ++line) {
                    for (let column = firstColumn; column <= lastColumn; ++column) {
                        const row = line * columns + column;
                        if (row < root.folder.count)
                            rows.push(row);
                    }
                }
                return rows;
            }

            objectName: "gridView"
            anchors.fill: parent
            anchors.rightMargin: 10
            visible: opacity > 0
            opacity: root.grid ? 1 : 0
            enabled: root.grid
            model: root.grid ? root.folder : null
            currentIndex: root.folder.currentRow
            cellWidth: Math.floor(width / Math.max(1, Math.floor(width / 124)))
            cellHeight: 136
            cacheBuffer: 400
            keyNavigationEnabled: false
            highlightFollowsCurrentItem: false
            boundsBehavior: Flickable.StopAtBounds
            // The mouse draws the selection frame instead of dragging the view.
            acceptedButtons: Qt.NoButton
            clip: true
            add: appear
            remove: vanish
            displaced: makeRoom

            T.ScrollBar.vertical: NexusScrollBar {
                parent: gridView.parent
                anchors.right: parent.right
                height: parent.height
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }

            FrameArea {
                view: gridView
                onChosen: (area, kept) => root.folder.selectRows(gridView.rowsIn(area), kept)
            }

            delegate: Item {
                id: cell

                required property int index
                required property var model

                width: gridView.cellWidth
                height: gridView.cellHeight

                FileTile {
                    anchors.fill: parent
                    anchors.margins: 3
                    index: cell.index
                    name: cell.model.name
                    url: cell.model.url
                    iconName: cell.model.iconName
                    typeText: cell.model.typeText
                    sizeText: cell.model.sizeText
                    modifiedText: cell.model.modifiedText
                    version: cell.model.version
                    folder: cell.model.folder
                    link: cell.model.link
                    hiddenFile: cell.model.hiddenFile
                    picture: cell.model.picture
                    selected: cell.model.selected
                    cut: cell.model.cut
                    showFocus: root.keyboardUsed && root.activeFocus && cell.index === root.folder.currentRow
                    onPressed: (modifiers, menu) => root.press(cell.index, modifiers, menu)
                    onReleased: modifiers => root.release(cell.index, modifiers)
                    onActivated: root.activated(cell.index)
                    onMenuRequested: (x, y) => {
                        const place = mapToItem(root, x, y);
                        root.menuRequested(cell.index, place.x, place.y);
                    }
                }
            }
        }

        ListHeader {
            id: header

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.rightMargin: 10
            visible: listView.visible
            opacity: listView.opacity
            columns: listColumns
            sortKey: root.folder.sortKey
            descending: root.folder.descending
            onSortRequested: key => root.sortRequested(key)
        }

        ListView {
            id: listView

            readonly property int rowHeight: 44

            function rowsIn(area: rect): list<int> {
                const rows = [];
                const last = Math.min(root.folder.count - 1, Math.floor((area.y + area.height) / rowHeight));
                for (let row = Math.max(0, Math.floor(area.y / rowHeight)); row <= last; ++row)
                    rows.push(row);
                return rows;
            }

            objectName: "listView"
            anchors.fill: parent
            anchors.topMargin: header.height + Theme.spaceXs
            anchors.rightMargin: 10
            visible: opacity > 0
            opacity: root.grid ? 0 : 1
            enabled: !root.grid
            model: root.grid ? null : root.folder
            currentIndex: root.folder.currentRow
            cacheBuffer: 400
            keyNavigationEnabled: false
            highlightFollowsCurrentItem: false
            boundsBehavior: Flickable.StopAtBounds
            acceptedButtons: Qt.NoButton
            clip: true
            add: appear
            remove: vanish
            displaced: makeRoom

            T.ScrollBar.vertical: NexusScrollBar {
                parent: listView.parent
                anchors.right: parent.right
                y: listView.y
                height: listView.height
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }

            FrameArea {
                view: listView
                onChosen: (area, kept) => root.folder.selectRows(listView.rowsIn(area), kept)
            }

            delegate: FileRow {
                id: row

                width: listView.width
                height: listView.rowHeight
                columns: listColumns
                showFocus: root.keyboardUsed && root.activeFocus && index === root.folder.currentRow
                onPressed: (modifiers, menu) => root.press(index, modifiers, menu)
                onReleased: modifiers => root.release(index, modifiers)
                onActivated: root.activated(index)
                onMenuRequested: (x, y) => {
                    const place = mapToItem(root, x, y);
                    root.menuRequested(index, place.x, place.y);
                }
            }
        }
    }

    ListColumns {
        id: listColumns

        available: listView.width
    }

    // A click on one of several selected files selects only that one, but not
    // before the button is up.
    function release(row: int, modifiers: int): void {
        if ((modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) === 0 && folder.selectedCount > 1)
            folder.select(row);
    }

    // The transitions are switched off and not taken away or given no duration.
    // Qt would then never finish them and leave a file on the screen that is
    // gone.
    Transition {
        id: appear

        enabled: root.moving

        ParallelAnimation {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.durationNormal
            }

            NumberAnimation {
                property: "scale"
                from: 0.85
                to: 1
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }
    }

    Transition {
        id: vanish

        enabled: root.moving

        ParallelAnimation {
            NumberAnimation {
                property: "opacity"
                to: 0
                duration: Theme.durationFast
            }

            NumberAnimation {
                property: "scale"
                to: 0.85
                duration: Theme.durationFast
            }
        }
    }

    Transition {
        id: makeRoom

        enabled: root.moving

        ParallelAnimation {
            NumberAnimation {
                properties: "x,y"
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }

            // A file that was still fading in when it had to move.
            NumberAnimation {
                properties: "opacity,scale"
                to: 1
                duration: Theme.durationFast
            }
        }
    }

    // Free space between and below the files of a view.
    component FrameArea: MouseArea {
        id: area

        required property Flickable view
        property point start
        property list<int> kept

        // The frame in the view's content, and rows selected before it.
        signal chosen(rect area, list<int> kept)

        z: -1
        width: view.width
        height: Math.max(view.contentHeight, view.height)
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true

        onPressed: event => {
            root.forceActiveFocus(Qt.MouseFocusReason);
            root.keyboardUsed = false;
            root.typed = "";
            const adding = (event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0;
            if (!adding)
                root.folder.clearSelection();
            kept = adding ? root.folder.selectedRows() : [];
            start = Qt.point(event.x, event.y);
        }
        onPositionChanged: event => {
            if (!(pressedButtons & Qt.LeftButton))
                return;
            const left = Math.max(0, Math.min(start.x, event.x));
            const top = Math.max(0, Math.min(start.y, event.y));
            frame.x = left;
            frame.y = top;
            frame.width = Math.min(width, Math.max(start.x, event.x)) - left;
            frame.height = Math.min(height, Math.max(start.y, event.y)) - top;
            if (!frame.visible && frame.width + frame.height < 8)
                return;
            frame.visible = true;
            chosen(Qt.rect(frame.x, frame.y, frame.width, frame.height), kept);
        }
        onReleased: event => {
            frame.visible = false;
            if (event.button === Qt.RightButton) {
                const place = mapToItem(root, event.x, event.y);
                root.menuRequested(-1, place.x, place.y);
            }
        }
        onCanceled: frame.visible = false

        Rectangle {
            id: frame

            visible: false
            radius: Theme.radiusSm
            color: Qt.alpha(Theme.colors.accent, 0.12)
            border.width: 1
            border.color: Theme.colors.accent
        }
    }
}
