pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Progress of operations that take longer than a moment.
Item {
    id: root

    required property FileOperations operations

    implicitHeight: column.implicitHeight > 0 ? column.implicitHeight + 2 * Theme.spaceSm : 0
    // Not from the height: rows of a hidden bar have none.
    visible: operations.tasks.some(task => (task as FileTask)?.showing)

    GlassSurface {
        anchors.fill: parent
        elevation: 2
    }

    ColumnLayout {
        id: column

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.spaceMd
        anchors.rightMargin: Theme.spaceSm
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.spaceXs

        Repeater {
            model: root.operations.tasks

            RowLayout {
                id: row

                required property FileTask modelData

                objectName: "task"
                Layout.fillWidth: true
                visible: modelData?.showing ?? false
                spacing: Theme.spaceMd

                Accessible.role: Accessible.Grouping
                Accessible.name: title.text

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSm

                        NexusLabel {
                            id: title

                            text: row.modelData?.title ?? ""
                            wrapMode: Text.NoWrap
                        }

                        NexusLabel {
                            Layout.fillWidth: true
                            role: NexusLabel.Role.Secondary
                            text: row.modelData?.detail ?? ""
                            wrapMode: Text.NoWrap
                            elide: Text.ElideMiddle
                        }

                        NexusLabel {
                            role: NexusLabel.Role.Secondary
                            visible: (row.modelData?.percent ?? -1) >= 0
                            text: qsTr("%1 %").arg(row.modelData?.percent ?? 0)
                        }
                    }

                    NexusProgressBar {
                        Layout.fillWidth: true
                        accessibleName: title.text
                        to: 100
                        // Nothing moves while the task waits for an answer.
                        indeterminate: (row.modelData?.percent ?? -1) < 0 && root.operations.question.text === undefined
                        value: Math.max(0, row.modelData?.percent ?? 0)
                    }
                }

                NexusIconButton {
                    objectName: "cancelTask"
                    symbol: "window-close-symbolic"
                    text: qsTr("Cancel")
                    onClicked: row.modelData.cancel()
                }
            }
        }
    }
}
