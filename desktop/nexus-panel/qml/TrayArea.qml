pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// Icons that other applications put into the panel.
ListView {
    id: root

    required property PanelPopups popups
    // More icons than fit here can be dragged into view.
    property real maximumWidth: Infinity

    width: Math.min(contentWidth, maximumWidth)
    orientation: ListView.Horizontal
    interactive: contentWidth > maximumWidth
    clip: interactive
    boundsBehavior: Flickable.StopAtBounds
    model: TrayModel

    Accessible.role: Accessible.ToolBar
    Accessible.name: qsTr("System tray")

    Behavior on width {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }

    add: Transition {
        NumberAnimation {
            properties: "opacity,scale"
            from: 0
            to: 1
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }
    remove: Transition {
        NumberAnimation {
            properties: "opacity,scale"
            to: 0
            duration: Theme.durationFast
        }
    }
    displaced: Transition {
        NumberAnimation {
            property: "x"
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
        // An item that is pushed aside while it appears must still get there.
        NumberAnimation {
            properties: "opacity,scale"
            to: 1
            duration: Theme.durationNormal
        }
    }

    delegate: PanelButton {
        id: button

        required property StatusNotifierItem item

        function showMenu(): void {
            const position = mapToGlobal(width / 2, height);
            if (item.menuPath !== "")
                root.popups.openTrayMenu(item, button);
            else
                item.contextMenu(position.x, position.y);
        }

        leftPadding: Theme.spaceSm - 1
        rightPadding: Theme.spaceSm - 1
        text: item.title
        tooltip: item.tooltip
        onClicked: {
            const position = mapToGlobal(width / 2, height);
            if (item.isMenu && item.menuPath !== "")
                showMenu();
            else
                item.activate(Window.window, position.x, position.y);
        }

        contentItem: Item {
            implicitWidth: Metrics.glyphSize

            TrayIcon {
                anchors.centerIn: parent
                width: Metrics.glyphSize
                height: Metrics.glyphSize
                source: button.item.icon
                color: Theme.colors.textPrimary
            }

            Rectangle {
                anchors.right: parent.right
                y: parent.height / 2 - Metrics.glyphSize / 2 - 2
                width: 7
                height: 7
                radius: 3.5
                color: Theme.colors.accent
                scale: button.item.needsAttention ? 1 : 0

                Behavior on scale {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutBack
                    }
                }
            }
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: button.showMenu()
        }

        TapHandler {
            acceptedButtons: Qt.MiddleButton
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: {
                const position = button.mapToGlobal(button.width / 2, button.height);
                button.item.secondaryActivate(position.x, position.y);
            }
        }

        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => {
                const horizontal = event.angleDelta.y === 0;
                button.item.scroll(horizontal ? event.angleDelta.x : event.angleDelta.y, horizontal);
            }
        }

        Connections {
            target: button.item

            function onMenuRequested(): void {
                button.showMenu();
            }
        }
    }
}
