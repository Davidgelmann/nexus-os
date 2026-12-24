pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import Nexus.UI

// Line of the last minute, one value a second with the newest on the right. The
// line glides to the left between two values. Only its position is animated,
// the geometry changes once a second.
Item {
    id: root

    property list<real> values
    property real maximum: 1
    property string accessibleName
    property int unit: Format.Unit.Share
    // Without the grid and the pointer's label, for small plots.
    property bool plain: false

    readonly property int seconds: 60
    readonly property real step: width / seconds
    // The line's middle stays inside, so its full width is visible at the ends.
    readonly property real inset: 1

    readonly property var linePoints: values.map((value, index) => Qt.point(width - (values.length - 1 - index) * step, yOf(value)))
    readonly property int pointedIndex: {
        if (!pointer.hovered || values.length === 0)
            return -1;
        const index = values.length - 1 - Math.round((width + slide.x - pointer.point.position.x) / step);
        return index >= 0 && index < values.length ? index : -1;
    }

    function yOf(value: real): real {
        return height - inset - Math.max(0, Math.min(1, value / maximum)) * (height - 2 * inset);
    }

    implicitWidth: 240
    implicitHeight: 120

    Accessible.role: Accessible.Chart
    Accessible.name: values.length > 0 ? qsTr("%1, now %2").arg(accessibleName).arg(Format.value(values[values.length - 1], unit)) : accessibleName

    onValuesChanged: {
        if (!Theme.reducedMotion && visible && values.length > 1)
            glide.restart();
    }

    Repeater {
        model: root.plain ? [1] : [0, 0.5, 1]

        Rectangle {
            required property real modelData

            y: Math.round(modelData * (root.height - 1))
            width: root.width
            height: 1
            color: Theme.colors.border
        }
    }

    Item {
        anchors.fill: parent
        clip: true

        Shape {
            id: slide

            width: parent.width
            height: parent.height
            visible: root.values.length > 1
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: "transparent"
                fillColor: Qt.alpha(Theme.colors.accent, 0.12)

                PathPolyline {
                    path: root.linePoints.length > 1 ? [Qt.point(root.linePoints[0].x, root.height), ...root.linePoints, Qt.point(root.width, root.height)] : []
                }
            }

            ShapePath {
                strokeColor: Theme.colors.accent
                strokeWidth: root.plain ? 1.5 : 2
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                capStyle: ShapePath.RoundCap

                PathPolyline {
                    path: root.linePoints
                }
            }

            NumberAnimation on x {
                id: glide

                running: false
                from: root.step
                to: 0
                duration: 1000
            }
        }
    }

    HoverHandler {
        id: pointer

        enabled: !root.plain
    }

    Item {
        id: mark

        readonly property real value: root.pointedIndex >= 0 ? root.values[root.pointedIndex] : 0

        visible: root.pointedIndex >= 0
        x: visible ? Math.round(root.width - (root.values.length - 1 - root.pointedIndex) * root.step + slide.x) : 0
        height: root.height

        Rectangle {
            width: 1
            height: parent.height
            color: Theme.colors.controlBorder
        }

        Rectangle {
            x: -5
            y: root.yOf(mark.value) - 5
            width: 10
            height: 10
            radius: 5
            color: Theme.colors.accent
            border.width: 1
            border.color: Theme.colors.surface
        }

        Rectangle {
            x: Math.max(-mark.x, Math.min(root.width - mark.x - width, -width / 2))
            y: -height - Theme.spaceXs
            width: note.implicitWidth + 2 * Theme.spaceSm
            height: note.implicitHeight + 2 * Theme.spaceXs
            radius: Theme.radiusSm
            color: Theme.colors.surface
            border.width: 1
            border.color: Theme.colors.border

            NexusLabel {
                id: note

                anchors.centerIn: parent
                font.pixelSize: Theme.fontCaption
                text: qsTr("%1, %2 s ago").arg(Format.value(mark.value, root.unit)).arg(root.values.length - 1 - root.pointedIndex)
            }
        }
    }
}
