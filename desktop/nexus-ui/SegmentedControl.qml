pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// Exclusive choice between a few options. `options` is a list of
// { value, label } objects. The owner updates `currentValue` on `selected`.
Rectangle {
    id: root

    property var options: []
    property int currentValue: -1
    property string accessibleName

    signal selected(int value)

    function selectAt(index: int): void {
        const target = repeater.itemAt(index) as T.AbstractButton;
        if (!target)
            return;
        target.forceActiveFocus(Qt.TabFocusReason);
        root.selected(root.options[index].value);
    }

    implicitWidth: row.implicitWidth + 2 * Theme.spaceXs
    implicitHeight: Theme.controlHeight + 2 * Theme.spaceXs
    radius: Theme.radiusMd + Theme.spaceXs
    color: Qt.alpha(Theme.colors.background, 0.6)
    border.width: 1
    border.color: Theme.colors.border

    Accessible.role: Accessible.Grouping
    Accessible.name: accessibleName

    SelectionPill {
        objectName: "selectionPill"
        offset: Qt.point(row.x, row.y)
        tint: Theme.colors.accent
        solidColor: Theme.colors.accent
        target: repeater.count > 0 ? repeater.itemAt(root.options.findIndex(option => option.value === root.currentValue)) : null
    }

    RowLayout {
        id: row

        anchors.fill: parent
        anchors.margins: Theme.spaceXs
        spacing: Theme.spaceXs

        Repeater {
            id: repeater

            model: root.options

            T.AbstractButton {
                id: segment

                required property var modelData
                required property int index
                readonly property bool current: modelData.value === root.currentValue

                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitWidth: Math.ceil(metrics.advanceWidth) + 2 * Theme.spaceMd
                text: modelData.label
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.weight: current ? Font.DemiBold : Font.Normal
                focusPolicy: Qt.StrongFocus
                onClicked: root.selected(modelData.value)

                Accessible.role: Accessible.RadioButton
                Accessible.name: text
                Accessible.checkable: true
                Accessible.checked: current
                Accessible.onPressAction: click()

                Keys.onLeftPressed: root.selectAt(index - 1)
                Keys.onRightPressed: root.selectAt(index + 1)

                scale: segment.pressed && !Theme.reducedMotion ? 0.97 : 1

                Behavior on scale {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: Theme.easeSpring
                    }
                }

                // Selected text is heavier. Reserving that width keeps the layout still.
                TextMetrics {
                    id: metrics

                    font.family: segment.font.family
                    font.pixelSize: segment.font.pixelSize
                    font.weight: Font.DemiBold
                    text: segment.text
                }

                background: Rectangle {
                    radius: Theme.radiusMd
                    color: Qt.alpha(Theme.colors.surfaceHover, segment.hovered && !segment.current ? 0.7 : 0)

                    Behavior on color {
                        ColorAnimation {
                            duration: Theme.durationFast
                        }
                    }

                    FocusRing {
                        shown: segment.visualFocus
                    }
                }

                contentItem: Text {
                    text: segment.text
                    font: segment.font
                    color: segment.current ? Theme.colors.onAccent : Theme.colors.textPrimary
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText

                    Behavior on color {
                        ColorAnimation {
                            duration: Theme.durationNormal
                        }
                    }
                }
            }
        }
    }
}
