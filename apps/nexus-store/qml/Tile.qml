import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// Pane of glass that opens something. It rises a little under the pointer.
T.AbstractButton {
    id: root

    default property alias content: holder.data

    implicitWidth: 240
    implicitHeight: 88
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    scale: pressed && !Theme.reducedMotion ? 0.98 : 1

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    Behavior on scale {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeSpring
        }
    }

    transform: Translate {
        y: root.hovered && !Theme.reducedMotion ? -2 : 0

        Behavior on y {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }
    }

    background: Item {
        GlassSurface {
            anchors.fill: parent
            radius: Theme.radiusLg
            interactive: true
        }

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusLg
            color: Theme.colors.surfaceHover
            opacity: root.hovered ? 0.45 : 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationFast
                }
            }
        }

        FocusRing {
            radius: Theme.radiusLg + 3
            shown: root.visualFocus
        }
    }

    contentItem: Item {
        id: holder
    }
}
