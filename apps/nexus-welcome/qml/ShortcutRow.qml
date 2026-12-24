pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Keys drawn as keycaps and what they do.
RowLayout {
    id: root

    required property list<string> keys
    required property string text

    spacing: Theme.spaceMd
    Accessible.role: Accessible.StaticText
    Accessible.name: keys.join(" + ") + ": " + text

    Row {
        // All explanations start at the same place.
        Layout.preferredWidth: 88
        spacing: Theme.spaceXs

        Repeater {
            model: root.keys

            Rectangle {
                id: cap

                required property string modelData

                width: Math.max(height, name.implicitWidth + 2 * Theme.spaceSm)
                height: 28
                radius: Theme.radiusSm
                color: Theme.colors.surface
                border.width: 1
                border.color: Theme.colors.controlBorder

                NexusLabel {
                    id: name

                    anchors.centerIn: parent
                    wrapMode: Text.NoWrap
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                    text: cap.modelData
                    Accessible.ignored: true
                }
            }
        }
    }

    NexusLabel {
        Layout.fillWidth: true
        text: root.text
        Accessible.ignored: true
    }
}
