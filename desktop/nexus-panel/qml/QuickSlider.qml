import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// A level from 0 to 1. `level` is the real value. While the user moves the
// slider it shows the wanted one.
T.Slider {
    id: root

    property real level: 0
    property string accessibleName
    property bool dimmed: false

    signal levelRequested(real level)

    implicitWidth: 200
    implicitHeight: 32
    from: 0
    to: 1
    stepSize: 0.05
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    wheelEnabled: true
    onMoved: {
        settle.restart();
        root.levelRequested(value);
    }

    Accessible.role: Accessible.Slider
    Accessible.name: accessibleName
    Accessible.onIncreaseAction: root.levelRequested(Math.min(1, value + stepSize))
    Accessible.onDecreaseAction: root.levelRequested(Math.max(0, value - stepSize))

    // Moving the slider would replace a plain binding. This one comes back.
    Binding {
        target: root
        property: "value"
        value: Math.max(0, Math.min(1, root.level))
        when: !root.pressed && !settle.running
        // The slider keeps what the user chose, not the value before that.
        restoreMode: Binding.RestoreNone
    }

    // The service confirms each step a moment later. Until then its old value
    // must not pull the slider back.
    Timer {
        id: settle

        interval: 400
    }

    background: Rectangle {
        x: 0
        y: (root.height - height) / 2
        width: root.width
        height: 6
        radius: 3
        color: Qt.alpha(Theme.colors.textPrimary, 0.12)

        Rectangle {
            width: root.handle.x + root.handle.width / 2
            height: parent.height
            radius: 3
            color: root.dimmed ? Theme.colors.controlBorder : Theme.colors.accent

            Behavior on color {
                ColorAnimation {
                    duration: Theme.durationFast
                }
            }
        }
    }

    handle: Rectangle {
        x: root.visualPosition * (root.width - width)
        y: (root.height - height) / 2
        width: 20
        height: 20
        radius: 10
        color: Theme.colors.surface
        border.width: root.pressed ? 6 : 5
        border.color: root.dimmed ? Theme.colors.controlBorder : Theme.colors.accent
        scale: root.pressed ? 1.15 : root.hovered ? 1.08 : 1

        Behavior on x {
            enabled: !root.pressed

            NumberAnimation {
                duration: Theme.durationFast
                easing.type: Easing.OutCubic
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
        Behavior on border.color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }

        FocusRing {
            radius: height / 2
            shown: root.visualFocus
        }
    }
}
