pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// Column titles of the list. A click sorts by the column, another one turns the
// order round.
Item {
    id: root

    required property ListColumns columns
    property int sortKey
    property bool descending: false

    signal sortRequested(int key)

    implicitHeight: 32

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 12

        Repeater {
            model: [
                {
                    key: FolderModel.SortKey.Name,
                    text: qsTr("Name"),
                    width: 1
                },
                {
                    key: FolderModel.SortKey.Date,
                    text: qsTr("Modified"),
                    width: root.columns.modified
                },
                {
                    key: FolderModel.SortKey.Type,
                    text: qsTr("Type"),
                    width: root.columns.type
                },
                {
                    key: FolderModel.SortKey.Size,
                    text: qsTr("Size"),
                    width: root.columns.size,
                    right: true
                }
            ]

            T.AbstractButton {
                id: title

                required property var modelData
                required property int index
                readonly property bool current: modelData.key === root.sortKey
                readonly property bool atRight: modelData.right === true

                objectName: "column-" + index
                Layout.fillWidth: index === 0
                Layout.preferredWidth: index === 0 ? 0 : modelData.width
                Layout.fillHeight: true
                visible: modelData.width > 0
                text: modelData.text
                focusPolicy: Qt.TabFocus
                onClicked: root.sortRequested(modelData.key)

                Accessible.name: current ? root.descending ? qsTr("%1, sorted descending").arg(text) : qsTr("%1, sorted ascending").arg(text) : text
                Accessible.onPressAction: click()

                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()

                background: FocusRing {
                    anchors.margins: 0
                    radius: Theme.radiusSm
                    shown: title.visualFocus
                }

                contentItem: Item {
                    Text {
                        id: label

                        anchors.verticalCenter: parent.verticalCenter
                        x: title.atRight ? parent.width - width - (title.current ? 16 : 0) : 0
                        text: title.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        font.weight: Font.DemiBold
                        color: title.hovered || title.current ? Theme.colors.textPrimary : Theme.colors.textSecondary
                        textFormat: Text.PlainText
                    }

                    NexusSymbol {
                        anchors.left: label.right
                        anchors.leftMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        visible: title.current
                        name: "go-up-symbolic"
                        size: 12
                        color: Theme.colors.accent
                        rotation: root.descending ? 180 : 0

                        Behavior on rotation {
                            NumberAnimation {
                                duration: Theme.durationNormal
                            }
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.colors.border
    }
}
