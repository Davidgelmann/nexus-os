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
    color: Theme.colors.background
    border.width: 1
    border.color: Theme.colors.border

    Accessible.role: Accessible.Grouping
    Accessible.name: accessibleName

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
                implicitWidth: contentItem.implicitWidth + 2 * Theme.spaceMd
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

                background: Rectangle {
                    radius: Theme.radiusMd
                    color: segment.current ? Theme.colors.accent : segment.hovered ? Theme.colors.surfaceHover : "transparent"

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
                }
            }
        }
    }
}
