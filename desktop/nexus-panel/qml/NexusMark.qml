import QtQuick
import QtQuick.Shapes
import Nexus.UI

// The NEXUS mark: a point where two paths meet, drawn as an N.
Item {
    id: root

    property bool hovered: false
    property int size: 20

    implicitWidth: size
    implicitHeight: size

    Shape {
        width: 24
        height: 24
        anchors.centerIn: parent
        scale: root.size / 24
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Theme.colors.textPrimary
            strokeWidth: 3
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: "M4.5 19.5V7C4.5 4.2 7.7 3.4 9.2 5.7 M19.5 4.5V17C19.5 19.8 16.3 20.6 14.8 18.3"
            }
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: root.size * 0.32
        height: width
        radius: width / 2
        color: Theme.colors.accent
        scale: root.hovered ? 1.35 : 1

        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.OutBack
            }
        }
    }
}
