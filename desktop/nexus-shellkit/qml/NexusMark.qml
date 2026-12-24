import QtQuick
import QtQuick.Shapes
import Nexus.UI

// The NEXUS mark in theme colours. Same shape as
// branding/logos/nexus-mark.svg, without its outer margin.
Item {
    id: root

    property bool hovered: false
    property int size: 20

    // The points at both ends grow under the pointer.
    property real pointRadius: hovered ? 24 : 17

    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    Behavior on pointRadius {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutBack
        }
    }

    Shape {
        width: 164
        height: 164
        anchors.centerIn: parent
        scale: root.size / 164
        preferredRendererType: Shape.CurveRenderer

        // Coordinates of the drawing start at 46, 46.
        ShapePath {
            strokeColor: Theme.colors.textPrimary
            strokeWidth: 20
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap

            PathSvg {
                path: "M34 58V142M130 22V106"
            }
        }

        ShapePath {
            strokeColor: Theme.colors.accent
            strokeWidth: 20
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap

            PathSvg {
                path: "M34 22L130 142"
            }
        }

        ShapePath {
            strokeWidth: -1
            fillColor: Theme.colors.accent

            PathAngleArc {
                centerX: 34
                centerY: 22
                radiusX: root.pointRadius
                radiusY: root.pointRadius
                sweepAngle: 360
            }
            PathAngleArc {
                moveToStart: true
                centerX: 130
                centerY: 142
                radiusX: root.pointRadius
                radiusY: root.pointRadius
                sweepAngle: 360
            }
        }
    }
}
