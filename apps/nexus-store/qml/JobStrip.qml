pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Running, waiting and failed changes at the bottom of the window. Invisible
// and without height while there are none.
Item {
    id: root

    readonly property int rowHeight: 60
    readonly property bool shown: Store.jobs.count > 0

    implicitHeight: shown ? Math.min(list.contentHeight, 3 * rowHeight + 20) + 2 * Theme.spaceSm : 0
    visible: height > 0
    opacity: shown ? 1 : 0

    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Current changes")

    Behavior on implicitHeight {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }
    }
    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationNormal
        }
    }

    GlassSurface {
        anchors.fill: parent
        radius: Theme.radiusLg
        elevation: 2
    }

    ListView {
        id: list

        objectName: "jobs"
        anchors.fill: parent
        anchors.margins: Theme.spaceSm
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        model: Store.jobs

        delegate: Item {
            id: row

            required property int job
            required property string title
            required property string iconName
            required property int jobState
            required property double fraction
            required property string stage
            required property bool cancellable
            required property string error

            readonly property bool active: jobState === JobQueue.Waiting || jobState === JobQueue.Running
            readonly property bool failed: jobState === JobQueue.Failed

            width: list.width
            height: Math.max(root.rowHeight, layout.implicitHeight + Theme.spaceSm)

            Accessible.role: Accessible.ListItem
            Accessible.name: failed ? error : active ? title + ", " + stage : title

            RowLayout {
                id: layout

                anchors.fill: parent
                anchors.leftMargin: Theme.spaceSm
                spacing: 12

                NexusSymbol {
                    visible: !appIcon.visible
                    name: row.failed ? "dialog-warning-symbolic" : row.active ? "view-refresh-symbolic" : "checkmark-symbolic"
                    size: 24
                    color: row.failed ? Theme.colors.danger : Theme.colors.accent
                }

                AppIcon {
                    id: appIcon

                    visible: row.iconName.length > 0 && row.active
                    size: 32
                    name: row.iconName
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        NexusLabel {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            wrapMode: row.failed ? Text.Wrap : Text.NoWrap
                            maximumLineCount: row.failed ? 4 : 1
                            text: row.failed ? row.error : row.title
                        }

                        NexusLabel {
                            visible: row.active
                            role: NexusLabel.Role.Secondary
                            font.pixelSize: Theme.fontCaption
                            wrapMode: Text.NoWrap
                            text: row.fraction >= 0 ? qsTr("%1, %2 %").arg(row.stage).arg(Math.round(row.fraction * 100)) : row.stage
                        }
                    }

                    NexusProgressBar {
                        Layout.fillWidth: true
                        visible: row.active
                        opacity: row.jobState === JobQueue.Waiting ? 0.4 : 1
                        indeterminate: row.jobState === JobQueue.Running && row.fraction < 0
                        value: Math.max(0, row.fraction)
                        accessibleName: row.title
                    }
                }

                NexusIconButton {
                    objectName: "jobButton"
                    visible: row.active || row.failed
                    enabled: row.failed || row.cancellable
                    symbol: "window-close-symbolic"
                    text: row.failed ? qsTr("Dismiss") : qsTr("Cancel")
                    onClicked: {
                        if (row.failed)
                            Store.jobs.dismiss(row.job);
                        else
                            Store.jobs.cancel(row.job);
                    }
                }
            }
        }

        add: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.durationNormal
            }
        }
        displaced: Transition {
            NumberAnimation {
                properties: "y"
                duration: Theme.durationNormal
            }
        }
    }
}
