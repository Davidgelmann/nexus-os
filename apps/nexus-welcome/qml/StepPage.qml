import QtQuick
import QtQuick.Layouts
import Nexus.UI

// One step: symbol, heading and one sentence, with the controls below, centred
// in the window. The pane of glass behind it belongs to the window and takes
// the shape that `pane` asks for, so it can flow from one step to the next.
NexusPage {
    id: root

    default property alias body: column.data
    property string symbol
    property string heading
    property string text
    property int preferredWidth: 640
    property int padding: width < 560 ? Theme.spaceMd : Theme.spaceXl - Theme.spaceSm

    readonly property real bodyWidth: Math.min(width - 2 * contentMargin, preferredWidth)
    readonly property real bodyTop: contentMargin + (spacer.visible ? spacer.Layout.preferredHeight + Theme.spaceLg : 0)
    // In the page's coordinates, for the unscrolled page.
    property rect pane: Qt.rect((width - bodyWidth) / 2, bodyTop, bodyWidth, holder.implicitHeight)
    property real paneRadius: Theme.radiusXl

    Accessible.name: heading

    Item {
        id: spacer

        Layout.preferredHeight: Math.floor((root.height - holder.implicitHeight) / 2) - root.contentMargin - Theme.spaceLg
        visible: Layout.preferredHeight > 0
    }

    Item {
        id: holder

        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: root.bodyWidth
        implicitHeight: column.implicitHeight + 2 * root.padding

        ColumnLayout {
            id: column

            x: root.padding
            y: root.padding
            width: parent.width - 2 * root.padding
            spacing: Theme.spaceMd

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 56
                implicitHeight: 56
                visible: root.symbol.length > 0
                radius: height / 2
                color: Theme.colors.accentSubtle

                NexusSymbol {
                    anchors.centerIn: parent
                    name: root.symbol
                    size: 28
                    color: Theme.colors.accent
                }
            }

            ColumnLayout {
                Layout.bottomMargin: Theme.spaceSm
                spacing: Theme.spaceSm
                visible: root.heading.length > 0

                NexusLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    role: NexusLabel.Role.Title
                    text: root.heading
                }

                NexusLabel {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 460
                    Layout.alignment: Qt.AlignHCenter
                    horizontalAlignment: Text.AlignHCenter
                    visible: text.length > 0
                    role: NexusLabel.Role.Secondary
                    text: root.text
                }
            }
        }
    }
}
