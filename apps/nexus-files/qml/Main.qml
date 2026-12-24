import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.ShellKit
import Nexus.AppKit

AppWindow {
    id: root

    readonly property bool compact: width < 720

    // Shown above the files until it is dismissed or replaced.
    property string notice
    property bool noticeIsError: false
    property bool noticeHasUndo: false
    property bool closeAnyway: false

    // Menus open where the pointer or the button is.
    property point menuPlace

    function say(text: string, withUndo: bool): void {
        notice = text;
        noticeIsError = false;
        noticeHasUndo = withUndo;
        noticeTimer.restart();
    }

    function complain(text: string): void {
        notice = text;
        noticeIsError = true;
        noticeHasUndo = false;
        noticeTimer.stop();
    }

    function openRow(row: int): void {
        if (row < 0)
            return;
        if (folderModel.isFolderAt(row)) {
            navigator.open(folderModel.urlAt(row));
        } else if (navigator.inTrash) {
            complain(qsTr("Restore this file before you open it."));
        } else {
            AppLauncher.openUrl(folderModel.urlAt(row));
        }
    }

    function openSelection(): void {
        const rows = folderModel.selectedRows();
        if (rows.length === 1) {
            openRow(rows[0]);
            return;
        }
        // Several folders cannot be shown in one window.
        for (const row of rows) {
            if (folderModel.isFolderAt(row))
                applications.openWindow(folderModel.urlAt(row));
            else
                openRow(row);
        }
    }

    function confirmDelete(urls: list<url>): void {
        if (urls.length === 0)
            return;
        deleteDialog.urls = urls;
        const only = folderModel.selectedRows();
        deleteDialog.title = urls.length === 1 ? qsTr("Delete “%1” permanently?").arg(folderModel.data(folderModel.index(only[0], 0), FolderModel.NameRole)) : qsTr("Delete %1 items permanently?").arg(urls.length);
        deleteDialog.show();
    }

    function paste(target: url): void {
        if (!clipboard.hasFiles || navigator.inTrash)
            return;
        if (clipboard.isCut())
            fileOperations.move(clipboard.urls(), target);
        else
            fileOperations.copy(clipboard.urls(), target);
    }

    function sortBy(key: int): void {
        if (settings.sortKey === key) {
            settings.descending = !settings.descending;
        } else {
            settings.sortKey = key;
            settings.descending = false;
        }
    }

    // Every action of menus, shortcuts and the keyboard goes through here.
    function run(id: string): void {
        const rows = folderModel.selectedRows();
        const urls = folderModel.selectedUrls();
        const inTrash = navigator.inTrash;
        switch (id) {
        case "open":
            openSelection();
            break;
        case "openWindow":
            if (rows.length === 1)
                applications.openWindow(urls[0]);
            break;
        case "openWith":
            if (rows.length !== 1)
                break;
            openWithMenu.entries = applications.applications(folderModel.mimeTypeAt(rows[0])).map(entry => ({
                        id: entry.id,
                        label: entry.label
                    }));
            openWithMenu.popup(scene, menuPlace.x, menuPlace.y);
            break;
        case "cut":
            if (!inTrash)
                clipboard.set(urls, true);
            break;
        case "copy":
            clipboard.set(urls, false);
            break;
        case "paste":
            paste(navigator.url);
            break;
        case "pasteInto":
            // The folder can be gone since the menu opened.
            if (rows.length === 1 && folderModel.isFolderAt(rows[0]))
                paste(urls[0]);
            break;
        case "rename":
            if (rows.length === 1 && !inTrash) {
                nameDialog.target = urls[0];
                nameDialog.askNewName(navigator.url, folderModel.fileNameAt(rows[0]), folderModel.isFolderAt(rows[0]));
            }
            break;
        case "trash":
            if (inTrash)
                confirmDelete(urls);
            else
                fileOperations.moveToTrash(urls);
            break;
        case "delete":
            confirmDelete(urls);
            break;
        case "restore":
            fileOperations.restore(urls);
            break;
        case "emptyTrash":
            emptyTrashDialog.show();
            break;
        case "properties":
            propertiesDialog.showFor(urls.length > 0 ? urls : [navigator.url]);
            break;
        case "newFolder":
            if (!inTrash)
                nameDialog.askNewFolder(navigator.url);
            break;
        case "selectAll":
            folderModel.selectAll();
            break;
        case "refresh":
            folderModel.refresh();
            break;
        case "undo":
            fileOperations.undo();
            notice = "";
            break;
        case "hidden":
            settings.showHidden = !settings.showHidden;
            break;
        case "grid":
            settings.grid = !settings.grid;
            break;
        case "name":
            settings.sortKey = FolderModel.SortKey.Name;
            break;
        case "size":
            settings.sortKey = FolderModel.SortKey.Size;
            break;
        case "date":
            settings.sortKey = FolderModel.SortKey.Date;
            break;
        case "type":
            settings.sortKey = FolderModel.SortKey.Type;
            break;
        case "descending":
            settings.descending = !settings.descending;
            break;
        case "newWindow":
            applications.openWindow(navigator.url);
            break;
        case "up":
            navigator.up();
            break;
        case "escape":
            search.stop();
            break;
        }
    }

    function openContextMenu(row: int, x: real, y: real): void {
        folderModel.selectWhenListed([]);
        menuPlace = view.mapToItem(scene, x, y);
        contextMenu.entries = row >= 0 ? itemEntries() : backgroundEntries();
        contextMenu.popup(scene, menuPlace.x, menuPlace.y);
    }

    function itemEntries(): list<var> {
        const rows = folderModel.selectedRows();
        const single = rows.length === 1;
        const isFolder = single && folderModel.isFolderAt(rows[0]);
        if (navigator.inTrash) {
            return [
                {
                    id: "restore",
                    label: qsTr("Restore"),
                    symbol: "edit-undo-symbolic",
                    enabled: navigator.atTrashRoot
                },
                {
                    id: "copy",
                    label: qsTr("Copy"),
                    symbol: "edit-copy-symbolic",
                    shortcut: "Ctrl+C"
                },
                {
                    separator: true
                },
                {
                    id: "delete",
                    label: qsTr("Delete permanently"),
                    symbol: "edit-delete-symbolic",
                    shortcut: "Del",
                    danger: true
                },
                {
                    separator: true
                },
                {
                    id: "properties",
                    label: qsTr("Properties"),
                    symbol: "document-properties-symbolic"
                }
            ];
        }
        const entries = [
            {
                id: "open",
                label: qsTr("Open"),
                symbol: isFolder ? "folder-open-symbolic" : "document-open-symbolic",
                shortcut: "Enter"
            }
        ];
        if (isFolder)
            entries.push({
                id: "openWindow",
                label: qsTr("Open in new window"),
                symbol: "window-new-symbolic"
            });
        else if (single && applications.applications(folderModel.mimeTypeAt(rows[0])).length > 0)
            entries.push({
                id: "openWith",
                label: qsTr("Open with…"),
                symbol: "system-run-symbolic"
            });
        entries.push({
            separator: true
        }, {
            id: "cut",
            label: qsTr("Cut"),
            symbol: "edit-cut-symbolic",
            shortcut: "Ctrl+X"
        }, {
            id: "copy",
            label: qsTr("Copy"),
            symbol: "edit-copy-symbolic",
            shortcut: "Ctrl+C"
        });
        if (isFolder && clipboard.hasFiles)
            entries.push({
                id: "pasteInto",
                label: qsTr("Paste into folder"),
                symbol: "edit-paste-symbolic"
            });
        entries.push({
            id: "rename",
            label: qsTr("Rename"),
            symbol: "edit-rename-symbolic",
            shortcut: "F2",
            enabled: single
        }, {
            separator: true
        }, {
            id: "trash",
            label: qsTr("Move to trash"),
            symbol: "user-trash-symbolic",
            shortcut: "Del"
        }, {
            id: "delete",
            label: qsTr("Delete permanently"),
            symbol: "edit-delete-symbolic",
            shortcut: "Shift+Del",
            danger: true
        }, {
            separator: true
        }, {
            id: "properties",
            label: qsTr("Properties"),
            symbol: "document-properties-symbolic"
        });
        return entries;
    }

    function backgroundEntries(): list<var> {
        const selectAll = {
            id: "selectAll",
            label: qsTr("Select all"),
            symbol: "edit-select-all-symbolic",
            shortcut: "Ctrl+A",
            enabled: folderModel.count > 0
        };
        if (navigator.inTrash) {
            return [selectAll,
                {
                    separator: true
                },
                {
                    id: "emptyTrash",
                    label: qsTr("Empty trash"),
                    symbol: "trash-empty-symbolic",
                    enabled: !navigator.atTrashRoot || folderModel.count > 0 || folderModel.filter.length > 0,
                    danger: true
                }
            ];
        }
        const entries = [
            {
                id: "newFolder",
                label: qsTr("New folder"),
                symbol: "folder-new-symbolic",
                shortcut: "Ctrl+Shift+N"
            },
            {
                id: "paste",
                label: qsTr("Paste"),
                symbol: "edit-paste-symbolic",
                shortcut: "Ctrl+V",
                enabled: clipboard.hasFiles
            },
            selectAll];
        if (fileOperations.undoText.length > 0)
            entries.push({
                id: "undo",
                label: fileOperations.undoText,
                symbol: "edit-undo-symbolic",
                shortcut: "Ctrl+Z"
            });
        entries.push({
            separator: true
        }, {
            id: "refresh",
            label: qsTr("Refresh"),
            symbol: "view-refresh-symbolic",
            shortcut: "F5"
        }, {
            id: "properties",
            label: qsTr("Properties"),
            symbol: "document-properties-symbolic"
        });
        return entries;
    }

    function mainEntries(): list<var> {
        const sorting = [["name", qsTr("Sort by name"), FolderModel.SortKey.Name], ["size", qsTr("Sort by size"), FolderModel.SortKey.Size], ["date", qsTr("Sort by date"), FolderModel.SortKey.Date], ["type", qsTr("Sort by type"), FolderModel.SortKey.Type]].map(entry => ({
                    id: entry[0],
                    label: entry[1],
                    checked: settings.sortKey === entry[2]
                }));
        return [navigator.inTrash ? {
                id: "emptyTrash",
                label: qsTr("Empty trash"),
                symbol: "trash-empty-symbolic",
                enabled: folderModel.count > 0 || folderModel.filter.length > 0,
                danger: true
            } : {
                id: "newFolder",
                label: qsTr("New folder"),
                symbol: "folder-new-symbolic",
                shortcut: "Ctrl+Shift+N"
            },
            {
                id: "newWindow",
                label: qsTr("New window"),
                symbol: "window-new-symbolic",
                shortcut: "Ctrl+N"
            },
            {
                id: "undo",
                label: fileOperations.undoText.length > 0 ? fileOperations.undoText : qsTr("Undo"),
                symbol: "edit-undo-symbolic",
                shortcut: "Ctrl+Z",
                enabled: fileOperations.undoText.length > 0
            },
            {
                separator: true
            },
            {
                id: "grid",
                label: settings.grid ? qsTr("Show as list") : qsTr("Show as grid"),
                symbol: settings.grid ? "view-list-details-symbolic" : "view-list-icons-symbolic"
            },
            {
                id: "hidden",
                label: qsTr("Show hidden files"),
                shortcut: "Ctrl+H",
                checked: settings.showHidden
            },
            {
                separator: true
            },
            ...sorting,
            {
                id: "descending",
                label: qsTr("Reverse order"),
                checked: settings.descending
            }
        ];
    }

    function placeEntries(): list<var> {
        const entries = [];
        for (let row = 0; row < placesModel.count; ++row) {
            const place = placesModel.index(row, 0);
            entries.push({
                id: "open " + row,
                label: placesModel.data(place, PlacesModel.NameRole),
                symbol: placesModel.data(place, PlacesModel.SymbolRole),
                checked: row === placesModel.rowForUrl(navigator.url) ? true : undefined
            });
            if (placesModel.data(place, PlacesModel.MountedRole))
                entries.push({
                    id: "eject " + row,
                    label: qsTr("Eject %1").arg(placesModel.data(place, PlacesModel.NameRole)),
                    symbol: "media-eject-symbolic"
                });
        }
        return entries;
    }

    function openRequested(): void {
        if (LaunchRequest.arguments.length > 0)
            navigator.openText(LaunchRequest.arguments[0], LaunchRequest.directory);
    }

    title: qsTr("%1 – Files").arg(navigator.crumbs[navigator.crumbs.length - 1].label)

    Component.onCompleted: {
        openRequested();
        view.forceActiveFocus();
    }

    onClosing: close => {
        if (fileOperations.tasks.length > 0 && !closeAnyway) {
            close.accepted = false;
            closeDialog.show();
        }
    }

    Navigation {
        id: navigator

        objectName: "navigation"
        onUrlChanged: {
            search.stop();
            if (root.noticeIsError)
                root.notice = "";
            if (!pathBar.editing && !root.modal)
                view.forceActiveFocus();
        }
        onFocusRequested: url => folderModel.selectWhenListed([url])
        onFailed: message => root.complain(message)
    }

    FolderModel {
        id: folderModel

        objectName: "folder"
        url: navigator.url
        showHidden: settings.showHidden
        sortKey: settings.sortKey
        descending: settings.descending
        filter: search.text
        cutUrls: clipboard.cutUrls
        onRenamed: url => navigator.replace(url)
    }

    FileOperations {
        id: fileOperations

        objectName: "operations"
        onFailed: message => root.complain(message)
        // Not while a menu or dialog is open that is about the selection.
        onCreated: urls => {
            if (!root.modal)
                folderModel.selectWhenListed(urls);
        }
        onMoved: urls => clipboard.clearMoved(urls)
        onMovedToTrash: count => root.say(count === 1 ? qsTr("1 item moved to the trash.") : qsTr("%1 items moved to the trash.").arg(count), true)
    }

    PlacesModel {
        id: placesModel

        objectName: "places"
        onOpened: url => navigator.open(url)
        // An open folder would keep the drive in use.
        onAboutToEject: url => {
            if (placesModel.rowForUrl(navigator.url) === placesModel.rowForUrl(url))
                navigator.home();
        }
        onEjected: name => root.say(qsTr("You can remove “%1” now.").arg(name), false)
        onFailed: message => root.complain(message)
    }

    FileClipboard {
        id: clipboard

        objectName: "clipboard"
    }

    OpenWith {
        id: applications

        onFailed: message => root.complain(message)
    }

    ViewSettings {
        id: settings
    }

    Connections {
        target: AppLauncher

        function onFailed(message: string): void {
            root.complain(message);
        }
    }

    Timer {
        id: noticeTimer

        interval: 8000
        onTriggered: root.notice = ""
    }

    Item {
        id: scene

        anchors.fill: parent

        RowLayout {
            anchors.fill: parent
            anchors.margins: root.compact ? Theme.spaceSm : Theme.spaceMd
            spacing: Theme.spaceMd

            PlacesPane {
                objectName: "sidebar"
                Layout.fillHeight: true
                visible: !root.compact
                places: placesModel
                // Reads the count too, so a new drive is found.
                currentRow: placesModel.count > 0 ? placesModel.rowForUrl(navigator.url) : -1
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: root.compact ? Theme.spaceSm : 12

                Item {
                    Layout.fillWidth: true
                    implicitHeight: Theme.controlHeight + 2 * Theme.spaceSm

                    GlassSurface {
                        anchors.fill: parent
                        elevation: 2
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm
                        spacing: Theme.spaceXs

                        NexusIconButton {
                            id: placesButton

                            objectName: "placesButton"
                            visible: root.compact
                            symbol: "sidebar-show-symbolic"
                            text: qsTr("Places")
                            onClicked: {
                                placesMenu.entries = root.placeEntries();
                                placesMenu.popup(this, 0, height + Theme.spaceSm);
                            }
                        }

                        NexusIconButton {
                            objectName: "backButton"
                            enabled: navigator.canGoBack
                            symbol: "go-previous-symbolic"
                            text: qsTr("Back")
                            onClicked: navigator.back()
                        }

                        NexusIconButton {
                            objectName: "forwardButton"
                            visible: !root.compact
                            enabled: navigator.canGoForward
                            symbol: "go-next-symbolic"
                            text: qsTr("Forward")
                            onClicked: navigator.forward()
                        }

                        NexusIconButton {
                            objectName: "upButton"
                            enabled: navigator.canGoUp
                            symbol: "go-up-symbolic"
                            text: qsTr("Folder above")
                            onClicked: navigator.up()
                        }

                        PathBar {
                            id: pathBar

                            objectName: "pathBar"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.leftMargin: Theme.spaceXs
                            Layout.rightMargin: Theme.spaceXs
                            visible: !(root.compact && search.open)
                            navigation: navigator
                            onFinished: view.forceActiveFocus()
                        }

                        SearchField {
                            id: search

                            objectName: "search"
                            Layout.fillWidth: root.compact && open
                            onFinished: {
                                view.forceActiveFocus();
                                if (text.length > 0 && folderModel.selectedCount === 0)
                                    folderModel.select(0);
                            }
                        }

                        NexusIconButton {
                            objectName: "viewButton"
                            visible: !root.compact
                            symbol: settings.grid ? "view-list-details-symbolic" : "view-list-icons-symbolic"
                            text: settings.grid ? qsTr("Show as list") : qsTr("Show as grid")
                            onClicked: {
                                root.run("grid");
                                view.forceActiveFocus();
                            }
                        }

                        NexusIconButton {
                            objectName: "menuButton"
                            symbol: "application-menu-symbolic"
                            text: qsTr("Menu")
                            onClicked: {
                                mainMenu.entries = root.mainEntries();
                                mainMenu.popup(this, width - mainMenu.preferredWidth, height + Theme.spaceSm);
                            }
                        }
                    }
                }

                MessageBanner {
                    objectName: "banner"
                    Layout.fillWidth: true
                    text: folderModel.error.length > 0 ? folderModel.error : root.notice
                    error: folderModel.error.length > 0 || root.noticeIsError
                    dismissible: folderModel.error.length === 0
                    onDismissed: root.notice = ""

                    NexusButton {
                        objectName: "undoButton"
                        visible: root.noticeHasUndo && folderModel.error.length === 0
                        text: qsTr("Undo")
                        onClicked: root.run("undo")
                    }

                    NexusButton {
                        visible: folderModel.error.length > 0
                        text: qsTr("Try again")
                        onClicked: folderModel.refresh()
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    GlassSurface {
                        anchors.fill: parent
                        radius: Theme.radiusXl
                        elevation: 1
                    }

                    FolderView {
                        id: view

                        objectName: "view"
                        anchors.fill: parent
                        anchors.margins: 12
                        anchors.rightMargin: Theme.spaceXs
                        anchors.bottomMargin: status.height
                        focus: true
                        folder: folderModel
                        grid: settings.grid
                        onActivated: row => root.openRow(row)
                        onCommand: id => root.run(id)
                        onMenuRequested: (row, x, y) => root.openContextMenu(row, x, y)
                        onSortRequested: key => root.sortBy(key)
                    }

                    EmptyState {
                        id: empty

                        readonly property bool failed: folderModel.error.length > 0

                        objectName: "emptyState"
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 2 * Theme.spaceLg, 420)
                        // Not for the moment in which a folder loads.
                        visible: opacity > 0
                        opacity: folderModel.count === 0 && !folderModel.loading ? 1 : 0
                        symbol: failed ? "dialog-cancel-symbolic" : folderModel.filter.length > 0 ? "edit-find-symbolic" : navigator.inTrash ? "user-trash-symbolic" : "folder-open-symbolic"
                        title: failed ? qsTr("This folder cannot be shown") : folderModel.filter.length > 0 ? qsTr("Nothing found") : navigator.atTrashRoot ? qsTr("The trash is empty") : qsTr("This folder is empty")
                        text: failed ? "" : folderModel.filter.length > 0 ? qsTr("No name in this folder contains “%1”.").arg(folderModel.filter) : ""

                        Behavior on opacity {
                            NumberAnimation {
                                duration: Theme.durationNormal
                            }
                        }

                        NexusButton {
                            visible: empty.failed
                            text: qsTr("Go to home folder")
                            onClicked: navigator.home()
                        }
                    }

                    RowLayout {
                        id: status

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.leftMargin: Theme.spaceLg
                        anchors.rightMargin: Theme.spaceLg
                        height: 36

                        NexusLabel {
                            objectName: "summary"
                            Layout.fillWidth: true
                            role: NexusLabel.Role.Secondary
                            font.pixelSize: Theme.fontCaption
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            text: folderModel.loading ? qsTr("Loading…") : folderModel.error.length > 0 ? "" : folderModel.summary
                        }
                    }
                }

                TaskBar {
                    objectName: "taskBar"
                    Layout.fillWidth: true
                    operations: fileOperations
                }
            }
        }

        NexusMenu {
            id: mainMenu

            objectName: "mainMenu"
            onTriggered: id => root.run(id)
        }

        NexusMenu {
            id: placesMenu

            objectName: "placesMenu"
            onTriggered: id => {
                const [action, row] = id.split(" ");
                if (action === "open")
                    placesModel.open(Number(row));
                else
                    placesModel.eject(Number(row));
            }
        }

        NexusMenu {
            id: contextMenu

            objectName: "contextMenu"
            preferredWidth: 260
            onTriggered: id => root.run(id)
        }

        NexusMenu {
            id: openWithMenu

            objectName: "openWithMenu"
            preferredWidth: 260
            onTriggered: id => applications.open(folderModel.selectedUrls(), id)
        }

        NameDialog {
            id: nameDialog

            // Kept from the start, because the selection can change meanwhile.
            property url target

            objectName: "nameDialog"
            operations: fileOperations
            onNamed: name => {
                if (currentName.length > 0)
                    fileOperations.rename(target, name);
                else
                    fileOperations.createFolder(folder, name);
            }
        }

        NexusDialog {
            id: deleteDialog

            property list<url> urls

            objectName: "deleteDialog"
            text: qsTr("This cannot be undone.")
            confirmText: qsTr("Delete")
            destructive: true
            onAccepted: fileOperations.deletePermanently(urls)
        }

        NexusDialog {
            id: emptyTrashDialog

            objectName: "emptyTrashDialog"
            title: qsTr("Empty the trash?")
            text: qsTr("Everything in the trash is deleted permanently. This cannot be undone.")
            confirmText: qsTr("Empty trash")
            destructive: true
            onAccepted: fileOperations.emptyTrash()
        }

        NexusDialog {
            id: closeDialog

            objectName: "closeDialog"
            title: qsTr("Files are still being copied or moved")
            text: qsTr("If you close the window now, this stops. Files that were not finished stay where they were.")
            confirmText: qsTr("Stop and close")
            cancelText: qsTr("Keep open")
            destructive: true
            onAccepted: {
                for (const task of [...fileOperations.tasks])
                    task.cancel();
                root.closeAnyway = true;
                root.close();
            }
        }

        PropertiesDialog {
            id: propertiesDialog

            objectName: "propertiesDialog"
        }

        ConflictDialog {
            id: conflictDialog

            objectName: "conflictDialog"
            operations: fileOperations
        }
    }

    Shortcut {
        enabled: !root.modal
        sequences: [StandardKey.Back]
        onActivated: navigator.back()
    }

    Shortcut {
        enabled: !root.modal
        sequences: [StandardKey.Forward]
        onActivated: navigator.forward()
    }

    Shortcut {
        enabled: !root.modal
        sequence: "Alt+Up"
        onActivated: navigator.up()
    }

    Shortcut {
        enabled: !root.modal
        sequence: "Alt+Home"
        onActivated: navigator.home()
    }

    Shortcut {
        enabled: !root.modal
        sequence: "Ctrl+L"
        onActivated: {
            if (root.compact)
                search.stop();
            pathBar.edit();
        }
    }

    Shortcut {
        enabled: !root.modal
        sequences: [StandardKey.Find]
        onActivated: search.start()
    }

    Shortcut {
        enabled: !root.modal
        sequences: [StandardKey.Refresh]
        onActivated: root.run("refresh")
    }

    Shortcut {
        enabled: !root.modal
        sequence: "Ctrl+N"
        onActivated: root.run("newWindow")
    }

    Shortcut {
        enabled: !root.modal
        sequence: "Ctrl+Shift+N"
        onActivated: root.run("newFolder")
    }

    Shortcut {
        enabled: !root.modal
        sequence: "Ctrl+H"
        onActivated: root.run("hidden")
    }

    Shortcut {
        enabled: !root.modal
        sequences: [StandardKey.Undo]
        onActivated: root.run("undo")
    }
}
