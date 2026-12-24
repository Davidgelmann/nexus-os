pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI
import Nexus.ShellKit

// The menu of a dock entry, or of the dock itself when the key is empty.
OverlayWindow {
    id: root

    required property DockModel dockModel
    required property var output
    property string key: ""
    property real anchorX: 0
    // Distance from the bottom of the screen to the top of the dock.
    property real clearance: 0
    property list<dockMenuEntry> entries
    property string expanded: ""
    // A menu that was opened with the mouse marks no entry before an arrow
    // key is pressed.
    property bool keyboardUsed: false

    function openFor(entryKey: string, center: real, dockHeight: real): void {
        key = entryKey;
        anchorX = center;
        clearance = dockHeight;
        expanded = "";
        keyboardUsed = false;
        entries = entryKey === "" ? [] : dockModel.menu(entryKey);
        if (entryKey !== "" && entries.length === 0) {
            return;
        }
        rows.contentY = 0;
        open = true;
        column.focusFirst();
    }

    function pick(entry: dockMenuEntry): void {
        if (entry.expandable) {
            expanded = expanded === entry.action ? "" : entry.action;
            return;
        }
        // Closed first, because the menu holds the keyboard that a window that
        // is activated should get.
        const target = key;
        dismiss();
        dockModel.trigger(target, entry.action, entry.argument);
    }

    // KWin closes the window for Alt+F4. Without this `open` stays true, so the
    // menu never comes back and the dock never hides again.
    onClosing: close => {
        close.accepted = false;
        root.dismiss();
    }

    scope: "nexus-dock-menu"
    title: qsTr("Dock menu")
    screen: output
    x: output.virtualX
    y: output.virtualY
    width: output.width
    height: output.height

    Item {
        id: card

        readonly property real space: root.height - root.clearance - 3 * Theme.spaceSm

        width: 264
        height: Math.min(space, column.height + 2 * Theme.spaceSm)
        x: Math.round(Math.max(Theme.spaceSm, Math.min(root.width - width - Theme.spaceSm, root.anchorX - width / 2)))
        y: root.height - root.clearance - Theme.spaceSm - height
        opacity: root.progress
        // Grows out of the icon.
        transform: Scale {
            origin.x: root.anchorX - card.x
            origin.y: card.height
            xScale: 0.9 + 0.1 * root.progress
            yScale: 0.9 + 0.1 * root.progress
        }

        Accessible.role: Accessible.PopupMenu
        Accessible.name: root.key === "" ? qsTr("Dock") : root.title

        // Clicks between the entries do not close the menu.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        ShellSurface {
            anchors.fill: parent

            Flickable {
                id: rows

                function reveal(item: Item): void {
                    const top = item.y;
                    if (top < contentY) {
                        contentY = top;
                    } else if (top + item.height > contentY + height) {
                        contentY = top + item.height - height;
                    }
                }

                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                contentHeight: column.height
                interactive: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                Column {
                    id: column

                    function items(): list<DockMenuItem> {
                        const found = [];
                        for (let i = 0; i < children.length; ++i) {
                            const item = children[i] as DockMenuItem;
                            if (item !== null && item.shown) {
                                found.push(item);
                            }
                        }
                        return found;
                    }

                    function focusFirst(): void {
                        const all = items();
                        if (all.length > 0) {
                            all[0].forceActiveFocus();
                        }
                    }

                    function focusItem(item: DockMenuItem): void {
                        root.keyboardUsed = true;
                        item.forceActiveFocus(Qt.TabFocusReason);
                        rows.reveal(item);
                    }

                    function moveFocus(step: int): void {
                        const all = items();
                        if (!root.keyboardUsed) {
                            focusItem(all[step > 0 ? 0 : all.length - 1]);
                            return;
                        }
                        const current = all.findIndex(item => item.activeFocus);
                        focusItem(all[(current + step + all.length) % all.length]);
                    }

                    width: rows.width
                    height: childrenRect.height

                    Keys.onDownPressed: moveFocus(1)
                    Keys.onUpPressed: moveFocus(-1)
                    Keys.onTabPressed: moveFocus(1)
                    Keys.onBacktabPressed: moveFocus(-1)
                    Keys.onPressed: event => {
                        const all = items();
                        if (event.key === Qt.Key_Home && all.length > 0) {
                            focusItem(all[0]);
                            event.accepted = true;
                        } else if (event.key === Qt.Key_End && all.length > 0) {
                            focusItem(all[all.length - 1]);
                            event.accepted = true;
                        }
                    }

                    Repeater {
                        model: root.entries

                        DockMenuItem {
                            required property dockMenuEntry modelData
                            required property int index

                            width: column.width
                            text: modelData.text
                            icon: modelData.icon
                            checkable: modelData.checkable
                            checked: modelData.checked
                            expandable: modelData.expandable
                            expanded: root.expanded !== "" && root.expanded === modelData.action
                            indented: modelData.parentAction !== ""
                            shown: modelData.parentAction === "" || modelData.parentAction === root.expanded
                            startsSection: index > 0 && root.entries[index - 1].section !== modelData.section
                            focusShown: root.keyboardUsed
                            onHovered: {
                                root.keyboardUsed = false;
                                forceActiveFocus(Qt.MouseFocusReason);
                            }
                            onPicked: root.pick(modelData)
                            onExpandRequested: open => root.expanded = open ? modelData.action : ""
                        }
                    }

                    DockMenuItem {
                        width: column.width
                        shown: root.key === ""
                        text: qsTr("Hide the dock automatically")
                        checkable: true
                        checked: ShellSettings.dockAutoHide
                        focusShown: root.keyboardUsed
                        onPicked: {
                            root.dismiss();
                            ShellSettings.dockAutoHide = !ShellSettings.dockAutoHide;
                        }
                    }
                }
            }
        }
    }
}
