pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    property string error
    property bool read: false

    function readOnce(): void {
        if (visible && !read) {
            read = true;
            layouts.load();
        }
    }

    objectName: "inputPage"
    title: qsTr("Keyboard and pointer")
    onVisibleChanged: readOnce()
    Component.onCompleted: readOnce()

    KeyboardLayouts {
        id: layouts

        onFailed: message => root.error = message
    }

    PointerDevices {
        id: pointers

        onFailed: message => root.error = message
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.error
        onDismissed: root.error = ""
    }

    ConnectCard {
        title: qsTr("Keyboard layouts")
        description: layouts.layouts.length > 1 ? qsTr("The first one is used after you log in.") : ""
        actions: NexusButton {
            objectName: "addLayout"
            enabled: !layouts.full
            text: qsTr("Add")
            symbol: "list-add-symbolic"
            onClicked: picker.ask()
        }

        ListView {
            id: list

            objectName: "layoutList"
            Layout.fillWidth: true
            Layout.preferredHeight: contentHeight
            interactive: false
            // Otherwise the view moves the keyboard focus when the first row moves.
            currentIndex: -1
            visible: count > 0
            model: KeyedListModel {
                key: "value"
                rows: layouts.layouts
            }

            Accessible.role: Accessible.List
            Accessible.name: qsTr("Keyboard layouts")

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

                width: ListView.view.width
                flat: true
                symbol: "input-keyboard-symbolic"
                text: entry.label

                NexusIconButton {
                    symbol: "go-up-symbolic"
                    text: qsTr("Move %1 up").arg(row.entry.label)
                    visible: list.count > 1
                    enabled: row.index > 0
                    onClicked: layouts.move(row.index, row.index - 1)
                }

                NexusIconButton {
                    symbol: "go-down-symbolic"
                    text: qsTr("Move %1 down").arg(row.entry.label)
                    visible: list.count > 1
                    enabled: row.index < list.count - 1
                    onClicked: layouts.move(row.index, row.index + 1)
                }

                NexusIconButton {
                    objectName: "removeLayout"
                    symbol: "list-remove-symbolic"
                    text: qsTr("Remove %1").arg(row.entry.label)
                    visible: list.count > 1
                    onClicked: layouts.remove(row.index)
                }
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: list.count === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("The keyboard uses the layout that was chosen when the system was installed. A layout that you add here replaces it.")
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: layouts.full
            role: NexusLabel.Role.Secondary
            text: qsTr("Four layouts are the most that can be used at the same time.")
        }
    }

    PointerCard {
        objectName: "mouseCard"
        title: qsTr("Mouse")
        device: pointers.mouse
        onEdited: (property, value) => pointers.set(false, property, value)
    }

    PointerCard {
        objectName: "touchpadCard"
        title: qsTr("Touchpad")
        device: pointers.touchpad
        onEdited: (property, value) => pointers.set(true, property, value)
    }

    NexusCard {
        Layout.fillWidth: true
        visible: !pointers.mouse.names && !pointers.touchpad.names

        EmptyState {
            objectName: "noPointer"
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceMd
            Layout.bottomMargin: Theme.spaceMd
            symbol: "input-mouse-symbolic"
            title: pointers.ready ? qsTr("No mouse or touchpad") : qsTr("The pointer settings are not available")
            text: pointers.ready ? qsTr("The settings appear here when one is connected.") : qsTr("They come from the window manager KWin, which runs only in a NEXUS session with real input devices.")
        }
    }

    PickerDialog {
        id: picker

        title: qsTr("Add a keyboard layout")
        confirmText: qsTr("Add")
        placeholder: qsTr("Search languages and layouts")
        options: layouts.available
        onPicked: value => layouts.add(value)
    }
}
