pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.ShellKit
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    readonly property var pinned: ShellSettings.pinnedApps

    function move(from: int, to: int): void {
        if (to < 0 || to >= pinned.length)
            return;
        const apps = [...pinned];
        apps.splice(to, 0, ...apps.splice(from, 1));
        ShellSettings.pinnedApps = apps;
    }

    objectName: "desktopPage"
    title: qsTr("Desktop")

    InstalledApplications {
        id: applications
    }

    ConnectCard {
        title: qsTr("Dock")

        ToggleRow {
            switchName: "dockAutoHide"
            text: qsTr("Hide the dock automatically")
            description: qsTr("It comes back when the pointer touches the edge of the screen.")
            value: ShellSettings.dockAutoHide
            onEdited: on => ShellSettings.dockAutoHide = on
        }

        SettingRow {
            Layout.fillWidth: true
            text: qsTr("Icon size")

            Image {
                Layout.preferredWidth: 48
                Layout.preferredHeight: 48
                source: "image://icon/folder"
                sourceSize: Qt.size(96, 96)
                scale: iconSize.valueAt(iconSize.position) / 96
                Accessible.ignored: true
            }

            NexusSlider {
                id: iconSize

                objectName: "dockIconSize"
                Layout.fillWidth: true
                accessibleName: qsTr("Icon size")
                from: 32
                to: 96
                stepSize: 4
                snapMode: NexusSlider.SnapAlways
                // The dock follows when the handle is released.
                live: false
                value: ShellSettings.dockIconSize
                onValueChanged: ShellSettings.dockIconSize = value
            }

            NexusLabel {
                Layout.preferredWidth: 40
                horizontalAlignment: Text.AlignRight
                role: NexusLabel.Role.Secondary
                text: qsTr("%1 px").arg(iconSize.valueAt(iconSize.position))
            }
        }
    }

    ConnectCard {
        title: qsTr("Pinned applications")
        description: qsTr("They are always in the dock, in this order. Alt with the up and down keys moves the focused one.")
        actions: NexusButton {
            objectName: "pinApplication"
            text: qsTr("Add")
            symbol: "list-add-symbolic"
            onClicked: {
                picker.options = applications.list(root.pinned);
                picker.ask();
            }
        }

        ListView {
            id: list

            objectName: "pinnedList"
            Layout.fillWidth: true
            Layout.preferredHeight: contentHeight
            interactive: false
            visible: count > 0
            // Otherwise the view moves the keyboard focus when the first row moves.
            currentIndex: -1
            model: KeyedListModel {
                key: "id"
                rows: applications.describe(root.pinned)
            }

            Accessible.role: Accessible.List
            Accessible.name: qsTr("Pinned applications")

            moveDisplaced: Transition {
                NumberAnimation {
                    property: "y"
                    duration: Theme.durationNormal
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Theme.easeGlide
                }
            }
            move: moveDisplaced
            removeDisplaced: moveDisplaced

            delegate: NexusListItem {
                id: row

                required property var entry
                required property int index

                function shift(distance: int): void {
                    root.move(index, index + distance);
                }

                objectName: "pinned-" + entry.id
                width: ListView.view.width
                flat: true
                focusPolicy: Qt.StrongFocus
                text: entry.name
                subtitle: entry.installed ? "" : qsTr("Not installed")
                picture: "image://icon/" + encodeURIComponent(entry.icon)

                Keys.onPressed: event => {
                    if (event.modifiers === Qt.AltModifier && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)) {
                        shift(event.key === Qt.Key_Up ? -1 : 1);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Delete) {
                        ShellSettings.setPinned(entry.id, false);
                        event.accepted = true;
                    }
                }

                NexusIconButton {
                    symbol: "go-up-symbolic"
                    text: qsTr("Move %1 up").arg(row.entry.name)
                    enabled: row.index > 0
                    onClicked: row.shift(-1)
                }

                NexusIconButton {
                    symbol: "go-down-symbolic"
                    text: qsTr("Move %1 down").arg(row.entry.name)
                    enabled: row.index < list.count - 1
                    onClicked: row.shift(1)
                }

                NexusIconButton {
                    objectName: "unpin"
                    symbol: "list-remove-symbolic"
                    text: qsTr("Remove %1 from the dock").arg(row.entry.name)
                    onClicked: ShellSettings.setPinned(row.entry.id, false)
                }
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: list.count === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("Nothing is pinned to the dock.")
        }
    }

    PickerDialog {
        id: picker

        title: qsTr("Add an application to the dock")
        confirmText: qsTr("Add")
        placeholder: qsTr("Search applications")
        onPicked: value => ShellSettings.setPinned(value, true)
    }
}
