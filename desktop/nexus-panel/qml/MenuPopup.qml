pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// A menu below a panel button. `entries` has the shape of DBusMenu.items, plus
// an optional `glyph`. Submenus slide in and replace the menu that they belong
// to, with a row that leads back.
PanelPopup {
    id: root

    property var entries: []
    property bool loading: false
    property string title

    // IDs of the open submenus, outermost first.
    property var path: []
    readonly property var current: {
        let result = {
            label: root.title,
            entries: root.entries
        };
        for (const id of path) {
            const parent = result.entries.find(entry => entry.id === id);
            if (!parent)
                break;
            result = {
                label: parent.label,
                entries: parent.submenu
            };
        }
        return result;
    }
    readonly property bool hasIcons: current.entries.some(entry => entry.glyph || entry.icon || entry.check)

    signal triggered(int id)
    signal submenuOpened(int id)

    function enter(entry: var): void {
        root.submenuOpened(entry.id);
        path = path.concat([entry.id]);
        slide.from = Theme.spaceLg;
        slide.restart();
        focusFirst();
    }

    function leave(): void {
        if (path.length === 0)
            return;
        path = path.slice(0, -1);
        slide.from = -Theme.spaceLg;
        slide.restart();
        focusFirst();
    }

    function focusFirst(): void {
        // The entries of the new menu exist after this function returns.
        Qt.callLater(() => root.moveFocus(-1, 1));
    }

    function moveFocus(from: int, step: int): void {
        const count = repeater.count;
        for (let i = 1; i <= count; ++i) {
            const index = ((from + step * i) % count + count) % count;
            const entry = repeater.itemAt(index) as MenuEntry;
            if (entry && entry.enabled) {
                entry.forceActiveFocus(Qt.TabFocusReason);
                flick.reveal(entry);
                return;
            }
        }
    }

    function run(entry: var): void {
        if (entry.isSubmenu) {
            enter(entry);
        } else {
            root.triggered(entry.id);
            open = false;
        }
    }

    accessibleName: root.title === "" ? qsTr("Menu") : root.title
    initialFocus: keys
    onOpening: path = []

    FocusScope {
        id: keys

        width: 248
        height: column.height + 2 * Theme.spaceSm - 2

        Accessible.role: Accessible.PopupMenu
        Accessible.name: root.accessibleName

        // Used until an entry has the focus.
        Keys.onDownPressed: root.moveFocus(-1, 1)
        Keys.onUpPressed: root.moveFocus(0, -1)
        Keys.onLeftPressed: root.leave()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Home)
                root.moveFocus(-1, 1);
            else if (event.key === Qt.Key_End)
                root.moveFocus(0, -1);
            else
                return;
            event.accepted = true;
        }

        Column {
            id: column

            x: Theme.spaceSm - 1
            y: Theme.spaceSm - 1
            width: parent.width - 2 * x
            transform: Translate {
                id: shift
            }

            ParallelAnimation {
                id: slide

                property real from: 0

                NumberAnimation {
                    target: shift
                    property: "x"
                    from: slide.from
                    to: 0
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    target: column
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: Theme.durationNormal
                }
            }

            // Which application or window the menu belongs to, or the way back.
            MenuEntry {
                id: heading

                readonly property bool isBack: root.path.length > 0

                visible: isBack || root.title !== ""
                width: parent.width
                // Not a choice at the top level, only a title.
                enabled: isBack
                muted: !isBack
                caption: true
                entry: ({
                        label: root.current.label,
                        glyph: isBack ? "chevron-left" : ""
                    })
                showIcon: isBack
                Accessible.name: isBack ? qsTr("Back from %1").arg(root.current.label) : root.current.label
                Accessible.role: isBack ? Accessible.MenuItem : Accessible.StaticText
                onClicked: root.leave()
                Keys.onDownPressed: root.moveFocus(-1, 1)
            }

            Flickable {
                id: flick

                function reveal(entry: Item): void {
                    if (entry.y < contentY)
                        contentY = entry.y;
                    else if (entry.y + entry.height > contentY + height)
                        contentY = entry.y + entry.height - height;
                }

                width: parent.width
                height: Math.min(contentHeight, root.maximumHeight - heading.height - Theme.spaceMd)
                contentHeight: list.height
                clip: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: list

                    width: parent.width

                    Repeater {
                        id: repeater

                        model: root.current.entries

                        MenuEntry {
                            required property var modelData
                            required property int index

                            width: list.width
                            entry: modelData
                            showIcon: root.hasIcons
                            onClicked: root.run(modelData)
                            onHighlighted: root.moveFocusTo(this)
                            Keys.onDownPressed: root.moveFocus(index, 1)
                            Keys.onUpPressed: root.moveFocus(index, -1)
                            Keys.onRightPressed: {
                                if (modelData.isSubmenu)
                                    root.enter(modelData);
                            }
                        }
                    }

                    NexusLabel {
                        visible: repeater.count === 0
                        width: parent.width
                        padding: Theme.spaceSm
                        role: NexusLabel.Role.Secondary
                        text: root.loading ? qsTr("Loading") : qsTr("This menu is empty")
                    }
                }
            }
        }
    }

    function moveFocusTo(entry: Item): void {
        entry.forceActiveFocus(Qt.MouseFocusReason);
    }
}
