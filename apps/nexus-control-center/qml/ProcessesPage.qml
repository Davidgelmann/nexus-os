pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.AppKit
import Nexus.UI

// The running programs. Not a NexusPage, because the list scrolls by itself.
Item {
    id: root

    required property bool watched

    readonly property bool narrow: width < 560
    readonly property int margin: width < 500 ? Theme.spaceMd : Theme.spaceXl
    readonly property int numberWidth: narrow ? 88 : 104
    readonly property int userWidth: 120
    readonly property var selected: processes.selected
    readonly property bool canEnd: selected.pid !== undefined && selected.own && !selected.itself
    // The process a question or a signal is about. It stays the same while the
    // selection in the list changes.
    property var target: ({})
    property string problem

    function askToEnd(): void {
        if (!canEnd)
            return;
        target = selected;
        endDialog.show();
    }

    function warningFor(role: int): string {
        switch (role) {
        case ProcessRole.Session:
            return qsTr("Your session depends on it. Without it you may be logged out at once, and unsaved work in all programs is lost.");
        case ProcessRole.Desktop:
            return qsTr("It is a part of the desktop. The panel, the sound or something else may stop working until you log in again.");
        default:
            return qsTr("Unsaved work in it is lost.");
        }
    }

    function selectAt(row: int): void {
        if (processes.count === 0)
            return;
        const next = Math.max(0, Math.min(processes.count - 1, row));
        processes.select(next);
        list.positionViewAtIndex(next, ListView.Contain);
    }

    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Processes")

    ProcessModel {
        id: processes

        objectName: "processModel"
        active: root.watched && root.visible
        search: search.text
    }

    ProcessControl {
        id: control

        onEnded: processes.refresh()
        onStillRunning: (pid, startTime, forced) => {
            if (forced) {
                root.problem = qsTr("The program could not be ended. It may be waiting for a device.");
            } else if (pid === root.target.pid && startTime === root.target.startTime) {
                forceDialog.show();
            } else {
                // Another program was chosen meanwhile.
                root.problem = qsTr("Program number %1 did not end when asked. Select it to try again.").arg(pid);
            }
        }
        onFailed: (pid, error) => root.problem = error === ProcessControl.NotAllowed ? qsTr("You are not allowed to end this program.") : qsTr("The program could not be ended.")
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: root.margin
        anchors.bottomMargin: Math.min(root.margin, Theme.spaceMd)
        anchors.leftMargin: Math.max(root.margin, (root.width - 760) / 2)
        anchors.rightMargin: anchors.leftMargin
        spacing: Theme.spaceMd

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Title
            text: qsTr("Processes")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.narrow ? 1 : 2
            columnSpacing: Theme.spaceMd
            rowSpacing: Theme.spaceSm

            NexusTextField {
                id: search

                objectName: "processSearch"
                Layout.fillWidth: true
                symbol: "edit-find-symbolic"
                placeholderText: qsTr("Search by name, user or number")
                Keys.onDownPressed: {
                    list.forceActiveFocus(Qt.TabFocusReason);
                    root.selectAt(0);
                }
                Keys.onEscapePressed: event => {
                    event.accepted = length > 0;
                    clear();
                }
            }

            SegmentedControl {
                Layout.fillWidth: root.narrow
                accessibleName: qsTr("Which programs")
                options: [
                    {
                        value: 1,
                        label: qsTr("Mine")
                    },
                    {
                        value: 0,
                        label: qsTr("All")
                    }
                ]
                currentValue: processes.ownOnly ? 1 : 0
                onSelected: value => processes.ownOnly = value === 1
            }
        }

        MessageBanner {
            Layout.fillWidth: true
            objectName: "processProblem"
            error: true
            text: root.problem
            onDismissed: root.problem = ""
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            GlassSurface {
                anchors.fill: parent
                radius: Theme.radiusXl
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceXs

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Header {
                        Layout.fillWidth: true
                        column: ProcessModel.Name
                        text: qsTr("Name")
                    }

                    Header {
                        Layout.preferredWidth: root.userWidth
                        visible: !root.narrow
                        column: ProcessModel.User
                        text: qsTr("User")
                    }

                    Header {
                        objectName: "sortProcessor"
                        Layout.preferredWidth: root.numberWidth
                        alignRight: true
                        column: ProcessModel.Processor
                        text: qsTr("Processor")
                    }

                    Header {
                        objectName: "sortMemory"
                        Layout.preferredWidth: root.numberWidth
                        alignRight: true
                        column: ProcessModel.Memory
                        text: qsTr("Memory")
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.colors.border
                }

                ListView {
                    id: list

                    objectName: "processList"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: processes
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    activeFocusOnTab: true
                    keyNavigationEnabled: false
                    currentIndex: -1
                    T.ScrollBar.vertical: NexusScrollBar {}

                    Accessible.role: Accessible.List
                    Accessible.name: qsTr("Programs")

                    Keys.onDownPressed: root.selectAt(processes.selectedRow + 1)
                    Keys.onUpPressed: root.selectAt(processes.selectedRow - 1)
                    Keys.onDeletePressed: root.askToEnd()
                    Keys.onPressed: event => {
                        const page = Math.floor(height / 40) - 1;
                        event.accepted = true;
                        if (event.key === Qt.Key_PageDown)
                            root.selectAt(processes.selectedRow + page);
                        else if (event.key === Qt.Key_PageUp)
                            root.selectAt(processes.selectedRow - page);
                        else if (event.key === Qt.Key_Home)
                            root.selectAt(0);
                        else if (event.key === Qt.Key_End)
                            root.selectAt(processes.count - 1);
                        else
                            event.accepted = false;
                    }

                    move: Transition {
                        NumberAnimation {
                            property: "y"
                            duration: Theme.durationSlow
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: Theme.easeGlide
                        }
                    }
                    moveDisplaced: move
                    addDisplaced: move
                    removeDisplaced: move

                    delegate: ProcessRow {
                        width: ListView.view.width
                        current: index === processes.selectedRow
                        showUser: !root.narrow
                        userWidth: root.userWidth
                        numberWidth: root.numberWidth
                        onClicked: {
                            list.forceActiveFocus(Qt.MouseFocusReason);
                            processes.select(index);
                        }
                    }

                    FocusRing {
                        parent: list
                        anchors.margins: 2
                        radius: Theme.radiusMd
                        shown: list.activeFocus && processes.selectedRow < 0
                    }

                    EmptyState {
                        parent: list
                        anchors.centerIn: parent
                        width: parent.width - 2 * Theme.spaceMd
                        visible: processes.ready && processes.count === 0
                        symbol: "edit-find-symbolic"
                        title: qsTr("No program found")
                        text: processes.ownOnly ? qsTr("It may belong to someone else. Choose All to see every program.") : qsTr("No running program matches your search.")
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.colors.border
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spaceSm
                    spacing: Theme.spaceMd

                    NexusLabel {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.spaceSm
                        objectName: "selectionText"
                        role: NexusLabel.Role.Secondary
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        text: root.selected.pid === undefined ? qsTr("%1 programs").arg(processes.count) : root.selected.itself ? qsTr("This is Control Center. Close its window to end it.") : root.selected.own ? qsTr("%1, number %2").arg(root.selected.name).arg(root.selected.pid) : qsTr("%1 belongs to someone else, so you cannot end it.").arg(root.selected.name)
                    }

                    NexusButton {
                        objectName: "endButton"
                        enabled: root.canEnd
                        symbol: "process-stop-symbolic"
                        text: qsTr("End")
                        Accessible.name: qsTr("End program")
                        onClicked: root.askToEnd()
                    }
                }
            }
        }
    }

    component Header: ProcessHeader {
        required property int column

        current: processes.sortColumn === column
        descending: processes.descending
        onClicked: processes.sortBy(column)
    }

    NexusDialog {
        id: endDialog

        objectName: "endDialog"
        title: qsTr("End %1?").arg(root.target.name ?? "")
        text: root.warningFor(root.target.role ?? ProcessRole.Program)
        confirmText: qsTr("End")
        destructive: true
        onAccepted: control.end(root.target.pid, root.target.startTime, false)
    }

    NexusDialog {
        id: forceDialog

        objectName: "forceDialog"
        title: qsTr("%1 is still running").arg(root.target.name ?? "")
        text: qsTr("It did not end when asked. Forcing it ends it at once, without a chance to save anything.")
        confirmText: qsTr("Force to end")
        cancelText: qsTr("Keep running")
        destructive: true
        onAccepted: control.end(root.target.pid, root.target.startTime, true)
    }
}
