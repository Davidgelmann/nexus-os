pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// List of packages that opens below its heading. `rows` is a list of
// { name, version, note }. A long list grows in steps, because each entry is
// an item of its own and a release upgrade has thousands of them.
Item {
    id: root

    property var rows: []
    property bool expanded: false
    property int limit: 40

    readonly property bool narrow: width < 460

    implicitHeight: expanded ? content.implicitHeight : 0
    visible: implicitHeight > 0
    enabled: expanded
    clip: true
    opacity: expanded ? 1 : 0

    Behavior on implicitHeight {
        NumberAnimation {
            duration: Theme.durationSlow
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }
    }
    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationNormal
        }
    }

    Loader {
        id: content

        width: root.width
        // Stays until the list has closed.
        active: root.expanded || root.height > 0
        sourceComponent: ColumnLayout {
            spacing: 12

            Item {
                implicitHeight: 1
            }

            Repeater {
                model: root.rows.slice(0, root.limit)

                GridLayout {
                    id: row

                    required property var modelData

                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    columns: root.narrow ? 1 : 2
                    columnSpacing: Theme.spaceMd
                    rowSpacing: 2

                    NexusLabel {
                        Layout.fillWidth: true
                        text: row.modelData.name
                    }

                    NexusLabel {
                        Layout.maximumWidth: root.narrow ? -1 : root.width * 0.5
                        Layout.fillWidth: root.narrow
                        visible: text.length > 0
                        role: NexusLabel.Role.Secondary
                        font.pixelSize: Theme.fontCaption
                        horizontalAlignment: root.narrow ? Text.AlignLeft : Text.AlignRight
                        text: row.modelData.version
                    }

                    NexusLabel {
                        Layout.fillWidth: true
                        Layout.columnSpan: root.narrow ? 1 : 2
                        visible: text.length > 0
                        role: NexusLabel.Role.Secondary
                        font.pixelSize: Theme.fontCaption
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: row.modelData.note
                    }
                }
            }

            NexusButton {
                Layout.leftMargin: 12
                objectName: "showMore"
                visible: root.rows.length > root.limit
                text: qsTr("Show more (%1 left)").arg((root.rows.length - root.limit).toLocaleString(Qt.locale(), "f", 0))
                onClicked: root.limit += 200
            }

            Item {
                implicitHeight: 1
            }
        }
    }
}
