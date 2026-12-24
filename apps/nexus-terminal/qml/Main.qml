pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.ShellKit

AppWindow {
    id: root

    property int currentTab: 0
    // Change of the font size in this window, on top of the preference.
    property int zoom: 0
    property int nextId: 0
    // Page of each tab by its id. The object is replaced to update bindings.
    property var pages: ({})
    // Tab to close, and text and tab to paste it into, once the question is
    // answered.
    property int askedTab: -1
    property int askedPasteTab: -1
    property string askedText
    property bool closeConfirmed: false
    // The current tab ended behind a dialog, so its focus is gone.
    property bool focusPending: false

    readonly property TerminalPage currentPage: tabs.count > 0 ? pages[tabs.get(Math.min(currentTab, tabs.count - 1)).tabId] ?? null : null
    readonly property int fontSize: Math.max(TerminalSettings.minimumFontSize, Math.min(TerminalSettings.maximumFontSize, TerminalSettings.fontSize + zoom))

    function openTab(directory: string, command: list<string>): void {
        const id = nextId++;
        // Complete before the page exists, because it may start at once.
        const properties = {
            tabId: id,
            directory: directory
        };
        if (command.length > 0)
            properties["command"] = command;
        const page = pageComponent.createObject(pageArea, properties) as TerminalPage;
        const changed = Object.assign({}, pages);
        changed[id] = page;
        pages = changed;
        tabs.append({
            tabId: id
        });
        currentTab = tabs.count - 1;
    }

    function openTabHere(): void {
        openTab(currentPage?.session.workingDirectory() ?? "", []);
    }

    function indexOf(tabId: int): int {
        for (let i = 0; i < tabs.count; ++i) {
            if (tabs.get(i).tabId === tabId)
                return i;
        }
        return -1;
    }

    function requestClose(index: int): void {
        const id = tabs.get(index).tabId;
        const program = pages[id].session.busyProgram();
        if (program.length === 0) {
            closeTab(id);
            return;
        }
        askedTab = id;
        closeDialog.title = qsTr("Close this tab?");
        closeDialog.text = qsTr("“%1” is still running in it and will be ended.").arg(program);
        closeDialog.confirmText = qsTr("Close tab");
        closeDialog.show();
    }

    function closeTab(tabId: int): void {
        const index = indexOf(tabId);
        if (index < 0)
            return;
        if (tabs.count === 1) {
            closeConfirmed = true;
            close();
            return;
        }
        // The question has no meaning any more. The text must not go to another tab.
        if (askedTab === tabId)
            closeDialog.close();
        if (askedPasteTab === tabId)
            pasteDialog.close();
        const page = pages[tabId];
        const changed = Object.assign({}, pages);
        delete changed[tabId];
        const next = currentTab > index || currentTab === tabs.count - 1 ? currentTab - 1 : currentTab;
        const wasCurrent = index === currentTab;
        tabs.remove(index);
        currentTab = next;
        pages = changed;
        page.destroy();
        if (wasCurrent) {
            focusPending = modal;
            focusTerminal();
        }
    }

    function selectTab(index: int): void {
        currentTab = (index + tabs.count) % tabs.count;
        focusTerminal();
    }

    function focusTerminal(): void {
        if (!modal)
            currentPage?.view.forceActiveFocus(Qt.OtherFocusReason);
    }

    function busyTabs(): list<string> {
        const programs = [];
        for (let i = 0; i < tabs.count; ++i) {
            const program = pages[tabs.get(i).tabId].session.busyProgram();
            if (program.length > 0)
                programs.push(program);
        }
        return programs;
    }

    function run(action: string): void {
        const view = currentPage?.view;
        if (!view)
            return;
        switch (action) {
        case "copy":
            return view.copy();
        case "paste":
            return view.paste();
        case "selectAll":
            return view.selectAll();
        case "openLink":
            return AppLauncher.openUrl(contextMenu.link);
        case "newTab":
            return openTabHere();
        case "closeTab":
            return requestClose(currentTab);
        case "find":
            return currentPage.find();
        case "larger":
            zoom = Math.min(zoom + 1, TerminalSettings.maximumFontSize - TerminalSettings.fontSize);
            return;
        case "smaller":
            zoom = Math.max(zoom - 1, TerminalSettings.minimumFontSize - TerminalSettings.fontSize);
            return;
        case "normalSize":
            zoom = 0;
            return;
        case "preferences":
            return preferences.show();
        }
    }

    // What the question about a paste shows. Text that is left out must be
    // announced, and characters that reverse or hide text must be seen.
    function pastePreview(text: string): string {
        const start = text.slice(0, 2000).replace(/\s+$/, "");
        return (/\S/.test(text.slice(start.length)) ? start + "\n…" : start).replace(/[\u061c\u200b-\u200f\u202a-\u202e\u2060-\u2069\ufeff]/g, "\ufffd");
    }

    onModalChanged: {
        if (!modal && focusPending) {
            focusPending = false;
            Qt.callLater(focusTerminal);
        }
    }

    title: currentPage?.title ?? qsTr("Terminal")

    onClosing: close => {
        if (closeConfirmed)
            return;
        const programs = busyTabs();
        if (programs.length === 0)
            return;
        close.accepted = false;
        if (modal)
            return;
        askedTab = -1;
        closeDialog.title = qsTr("Close the terminal?");
        closeDialog.text = programs.length === 1 ? qsTr("“%1” is still running and will be ended.").arg(programs[0]) : qsTr("%1 programs are still running and will be ended.").arg(programs.length);
        closeDialog.confirmText = qsTr("Close");
        closeDialog.show();
    }

    Component.onCompleted: openTab(StartPlan.folder(LaunchRequest.arguments, LaunchRequest.directory), StartPlan.command(LaunchRequest.arguments, LaunchRequest.directory))

    ListModel {
        id: tabs
    }

    Component {
        id: pageComponent

        TerminalPage {
            id: page

            required property int tabId

            objectName: "page" + tabId
            anchors.fill: parent
            current: root.currentPage === page
            takesFocus: !root.modal
            fontSize: root.fontSize
            onCompleted: root.closeTab(tabId)
            onCloseRequested: root.requestClose(root.indexOf(tabId))
            onPasteNeedsConfirmation: text => {
                root.askedText = text;
                root.askedPasteTab = page.tabId;
                pasteDialog.show();
            }
            onContextMenuRequested: (x, y) => {
                contextMenu.link = page.view.linkAt(x - page.view.x, y - page.view.y);
                contextMenu.popup(page, x, y);
            }
            onLinkActivated: link => AppLauncher.openUrl(link)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spaceSm
        spacing: Theme.spaceSm

        TabBar {
            objectName: "tabBar"
            Layout.fillWidth: true
            tabs: tabs
            currentIndex: root.currentTab
            pages: root.pages
            onActivated: index => root.selectTab(index)
            onCloseRequested: index => root.requestClose(index)
            onNewRequested: root.openTabHere()
            onMenuRequested: button => mainMenu.popup(button, button.width - mainMenu.preferredWidth, button.height + Theme.spaceXs)
        }

        MessageBanner {
            id: launchError

            Layout.fillWidth: true
            error: true
            onDismissed: text = ""
        }

        GlassSurface {
            id: pageArea

            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusLg
            elevation: 1
            // Stronger than other panes, because small coloured text is on it.
            tint: Qt.alpha(Theme.dark ? Theme.colors.background : Theme.colors.surface, 0.84)
            solidColor: Theme.dark ? Theme.colors.background : Theme.colors.surface
        }
    }

    Connections {
        target: AppLauncher

        function onFailed(message: string): void {
            launchError.text = message;
        }
    }

    NexusMenu {
        id: contextMenu

        property url link

        objectName: "contextMenu"
        preferredWidth: 270
        entries: [...(link.toString().length > 0 ? [
                    {
                        id: "openLink",
                        label: qsTr("Open link"),
                        symbol: "link-symbolic"
                    },
                    {
                        separator: true
                    }
                ] : []),
            {
                id: "copy",
                label: qsTr("Copy"),
                symbol: "edit-copy-symbolic",
                shortcut: qsTr("Ctrl+Shift+C"),
                enabled: root.currentPage?.view.hasSelection ?? false
            },
            {
                id: "paste",
                label: qsTr("Paste"),
                symbol: "edit-paste-symbolic",
                shortcut: qsTr("Ctrl+Shift+V"),
                enabled: root.currentPage?.session.running ?? false
            },
            {
                id: "selectAll",
                label: qsTr("Select all"),
                symbol: "edit-select-all-symbolic",
                shortcut: qsTr("Ctrl+Shift+A")
            },
            {
                separator: true
            },
            ...root.commonEntries]
        onTriggered: id => root.run(id)
    }

    readonly property list<var> commonEntries: [
        {
            id: "find",
            label: qsTr("Find"),
            symbol: "system-search-symbolic",
            shortcut: qsTr("Ctrl+Shift+F")
        },
        {
            id: "newTab",
            label: qsTr("New tab"),
            symbol: "tab-new-symbolic",
            shortcut: qsTr("Ctrl+Shift+T")
        },
        {
            id: "closeTab",
            label: qsTr("Close tab"),
            symbol: "tab-close-symbolic",
            shortcut: qsTr("Ctrl+Shift+W")
        },
        {
            separator: true
        },
        {
            id: "preferences",
            label: qsTr("Preferences"),
            symbol: "configure-symbolic",
            shortcut: qsTr("Ctrl+,")
        }
    ]

    NexusMenu {
        id: mainMenu

        objectName: "mainMenuPopup"
        preferredWidth: 270
        entries: [
            {
                id: "larger",
                label: qsTr("Larger text"),
                symbol: "zoom-in-symbolic",
                shortcut: qsTr("Ctrl++")
            },
            {
                id: "smaller",
                label: qsTr("Smaller text"),
                symbol: "zoom-out-symbolic",
                shortcut: qsTr("Ctrl+-")
            },
            {
                id: "normalSize",
                label: qsTr("Normal size"),
                symbol: "zoom-original-symbolic",
                shortcut: qsTr("Ctrl+0"),
                enabled: root.zoom !== 0
            },
            {
                separator: true
            },
            ...root.commonEntries]
        onTriggered: id => root.run(id)
    }

    PreferencesDialog {
        id: preferences

        objectName: "preferences"
    }

    NexusDialog {
        id: closeDialog

        objectName: "closeDialog"
        destructive: true
        onAccepted: {
            if (root.askedTab >= 0) {
                root.closeTab(root.askedTab);
            } else {
                root.closeConfirmed = true;
                root.close();
            }
        }
    }

    NexusDialog {
        id: pasteDialog

        objectName: "pasteDialog"
        title: qsTr("Paste several lines?")
        text: qsTr("Each line may run as a command at once. Paste only text that you trust.")
        confirmText: qsTr("Paste")
        preferredWidth: 520
        onAccepted: root.pages[root.askedPasteTab]?.view.pasteText(root.askedText, true)

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: preview.implicitHeight + 2 * Theme.spaceSm
            radius: Theme.radiusMd
            color: Theme.colors.background
            border.width: 1
            border.color: Theme.colors.border

            Text {
                id: preview

                objectName: "pastePreview"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.spaceSm
                // A line break at the end would look like an empty line.
                text: root.pastePreview(root.askedText)
                font.family: TerminalSettings.fontFamily
                font.pixelSize: 13
                color: Theme.colors.textPrimary
                maximumLineCount: 8
                elide: Text.ElideRight
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
            }
        }
    }

    component Action: Shortcut {
        id: action

        required property string name

        enabled: !root.modal
        context: Qt.WindowShortcut
        onActivated: root.run(name)
    }

    Action {
        name: "copy"
        sequence: "Ctrl+Shift+C"
    }
    Action {
        name: "paste"
        sequence: "Ctrl+Shift+V"
    }
    Action {
        name: "selectAll"
        sequence: "Ctrl+Shift+A"
    }
    Action {
        name: "newTab"
        sequence: "Ctrl+Shift+T"
    }
    Action {
        name: "closeTab"
        sequence: "Ctrl+Shift+W"
    }
    Action {
        name: "find"
        sequence: "Ctrl+Shift+F"
    }
    Action {
        name: "larger"
        sequences: ["Ctrl++", "Ctrl+=", "Ctrl+Shift+=", "Ctrl+Shift++"]
    }
    Action {
        name: "smaller"
        sequence: "Ctrl+-"
    }
    Action {
        name: "normalSize"
        sequence: "Ctrl+0"
    }
    Action {
        name: "preferences"
        sequence: "Ctrl+,"
    }
    Shortcut {
        enabled: !root.modal
        sequence: "Ctrl+PgUp"
        onActivated: root.selectTab(root.currentTab - 1)
    }
    Shortcut {
        enabled: !root.modal
        sequence: "Ctrl+PgDown"
        onActivated: root.selectTab(root.currentTab + 1)
    }
}
