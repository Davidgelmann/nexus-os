import QtQuick
import QtQuick.Templates as T

// Progress from `from` to `to`, or a travelling bar while `indeterminate`.
T.ProgressBar {
    id: root

    property string accessibleName

    implicitWidth: 200
    implicitHeight: 6

    Accessible.name: accessibleName

    background: Rectangle {
        radius: 3
        color: Theme.colors.surfaceHover
    }

    contentItem: Item {
        clip: true

        Rectangle {
            id: bar

            property real phase: 0

            x: root.indeterminate ? Theme.reducedMotion ? 0 : (parent.width + width) * phase - width : 0
            width: root.indeterminate ? Theme.reducedMotion ? parent.width : parent.width * 0.35 : root.visualPosition * parent.width
            height: parent.height
            radius: 3
            opacity: root.indeterminate && Theme.reducedMotion ? 0.5 : 1
            color: Theme.colors.accent

            Behavior on width {
                enabled: !root.indeterminate

                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }

            NumberAnimation on phase {
                running: root.indeterminate && root.visible && !Theme.reducedMotion
                from: 0
                to: 1
                duration: 1400
                loops: Animation.Infinite
                easing.type: Easing.InOutQuad
            }
        }
    }
}
