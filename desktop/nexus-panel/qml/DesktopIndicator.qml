pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// One dot for each virtual desktop. The current one is a longer pill.
Item {
    id: root

    readonly property int cell: 18
    readonly property int currentCell: 30

    visible: VirtualDesktops.count > 1
    implicitWidth: visible ? row.width + 2 * Theme.spaceSm : 0

    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Virtual desktops")

    WheelHandler {
        property real pending: 0

        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            pending += event.angleDelta.y + event.angleDelta.x;
            const steps = Math.trunc(pending / 120);
            if (steps !== 0) {
                pending -= steps * 120;
                VirtualDesktops.step(-steps);
            }
        }
    }

    Row {
        id: row

        x: Theme.spaceSm
        height: parent.height

        Repeater {
            model: VirtualDesktops.count

            PanelButton {
                id: desktop

                required property int index
                readonly property bool current: index === VirtualDesktops.current

                width: current ? root.currentCell : root.cell
                text: VirtualDesktops.names[index] ?? qsTr("Desktop %1").arg(index + 1)
                Accessible.role: Accessible.PageTab
                Accessible.selected: current
                onClicked: VirtualDesktops.activate(index)
                onScrolled: steps => VirtualDesktops.step(-steps)

                Behavior on width {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }

                background: null

                Rectangle {
                    x: (parent.width - width) / 2
                    y: Metrics.gap + (Metrics.barHeight - height) / 2
                    width: desktop.current ? 22 : 8
                    height: 8
                    radius: 4
                    color: desktop.current ? Theme.colors.accent : Qt.alpha(Theme.colors.textPrimary, desktop.hovered ? 0.6 : 0.3)
                    scale: desktop.down ? 0.85 : 1

                    Behavior on width {
                        NumberAnimation {
                            duration: Theme.durationNormal
                            easing.type: Easing.OutCubic
                        }
                    }
                    Behavior on color {
                        ColorAnimation {
                            duration: Theme.durationFast
                        }
                    }
                    Behavior on scale {
                        NumberAnimation {
                            duration: Theme.durationFast
                        }
                    }
                }
            }
        }
    }
}
