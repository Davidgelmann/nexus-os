pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// Sidebar of glass with the user's folders, the trash and drives.
Item {
    id: root

    required property PlacesModel places
    property int currentRow: -1

    function moveFocus(from: int, offset: int): void {
        repeater.itemAt(from + offset)?.forceActiveFocus(Qt.TabFocusReason);
    }

    implicitWidth: 224

    GlassSurface {
        anchors.fill: parent
        radius: Theme.radiusXl
        elevation: 2
    }

    NexusLabel {
        id: heading

        x: 2 * Theme.spaceMd
        y: Theme.spaceLg
        role: NexusLabel.Role.Heading
        text: qsTr("Files")
    }

    Flickable {
        id: scroll

        anchors.fill: parent
        anchors.margins: Theme.spaceMd
        anchors.topMargin: heading.height + 2 * Theme.spaceLg
        contentWidth: width
        contentHeight: column.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: contentHeight > height
        T.ScrollBar.vertical: NexusScrollBar {}

        SelectionPill {
            vertical: true
            tint: Theme.colors.accentSubtle
            solidColor: Theme.colors.accentSubtle
            target: repeater.count > 0 ? repeater.itemAt(root.currentRow) : null
        }

        ColumnLayout {
            id: column

            width: scroll.width
            spacing: Theme.spaceXs

            Accessible.role: Accessible.List
            Accessible.name: qsTr("Places")

            Repeater {
                id: repeater

                model: root.places

                NavigationItem {
                    id: item

                    required property int index
                    required property string name
                    required property bool drive
                    required property bool mounted
                    required property bool busy
                    required property bool firstDrive
                    required property var model

                    objectName: "place-" + index
                    Layout.fillWidth: true
                    Layout.topMargin: firstDrive ? 40 : 0
                    text: name
                    symbol: model.symbol
                    current: index === root.currentRow
                    rightPadding: ejectButton.visible ? 36 : 0
                    enabled: !busy
                    onClicked: root.places.open(index)

                    Accessible.role: Accessible.ListItem
                    Accessible.description: drive && !mounted ? qsTr("Not mounted") : ""

                    Keys.onUpPressed: root.moveFocus(index, -1)
                    Keys.onDownPressed: root.moveFocus(index, 1)
                    Keys.onDeletePressed: {
                        if (mounted)
                            root.places.eject(index);
                    }

                    NexusLabel {
                        x: Theme.spaceMd
                        y: -height - Theme.spaceSm
                        visible: item.firstDrive
                        role: NexusLabel.Role.Secondary
                        font.pixelSize: Theme.fontCaption
                        text: qsTr("Drives")
                    }

                    NexusIconButton {
                        id: ejectButton

                        objectName: "eject-" + item.index
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.spaceXs
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32
                        height: 32
                        visible: item.mounted
                        symbol: "media-eject-symbolic"
                        symbolSize: 16
                        text: qsTr("Eject %1").arg(item.name)
                        onClicked: root.places.eject(item.index)
                    }
                }
            }
        }
    }
}
