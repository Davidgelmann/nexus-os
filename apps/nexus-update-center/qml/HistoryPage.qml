pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI
import Nexus.AppKit

// What was installed when, by day. A list instead of a NexusPage, because a log
// can have thousands of runs.
Item {
    id: root

    required property HistoryModel history

    readonly property int contentMargin: width < 500 ? Theme.spaceMd : Theme.spaceXl
    readonly property int contentWidth: Math.min(width - 2 * contentMargin, 760)
    // Rows that the user opened or closed. While searching, the matches show.
    property var toggledRows: ({})

    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("History")

    Connections {
        target: root.history

        function onModelReset(): void {
            root.toggledRows = {};
        }
    }

    ColumnLayout {
        id: header

        anchors.top: parent.top
        anchors.topMargin: root.contentMargin
        anchors.horizontalCenter: parent.horizontalCenter
        width: root.contentWidth
        spacing: Theme.spaceMd

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Title
            text: qsTr("History")
        }

        NexusTextField {
            id: search

            objectName: "search"
            Layout.fillWidth: true
            visible: root.history.total > 0
            symbol: "edit-find-symbolic"
            placeholderText: qsTr("Search packages")
            onTextChanged: root.history.filter = text
            Keys.onEscapePressed: event => {
                event.accepted = length > 0;
                clear();
            }
            Keys.onDownPressed: list.focusRow(0)
        }

        MessageBanner {
            Layout.fillWidth: true
            dismissible: false
            text: root.history.unreadable.length > 0 ? qsTr("Some logs could not be read, so entries are missing: %1").arg(root.history.unreadable.join(", ")) : ""
        }
    }

    ListView {
        id: list

        function focusRow(index: int): void {
            if (count === 0)
                return;
            currentIndex = Math.max(0, Math.min(count - 1, index));
            positionViewAtIndex(currentIndex, ListView.Contain);
            (currentItem as Holder)?.item.takeFocus();
        }

        objectName: "historyList"
        anchors.top: header.bottom
        anchors.topMargin: Theme.spaceSm
        anchors.bottom: parent.bottom
        width: parent.width
        visible: root.history.count > 0
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        bottomMargin: root.contentMargin
        cacheBuffer: 600
        model: root.history
        keyNavigationEnabled: false
        T.ScrollBar.vertical: NexusScrollBar {}

        Keys.onDownPressed: focusRow(currentIndex + 1)
        Keys.onUpPressed: {
            if (currentIndex > 0)
                focusRow(currentIndex - 1);
            else
                search.forceActiveFocus(Qt.BacktabFocusReason);
        }

        section.property: "day"
        section.delegate: Item {
            id: section

            required property string section

            width: ListView.view.width
            height: label.implicitHeight + Theme.spaceMd + Theme.spaceSm

            NexusLabel {
                id: label

                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.spaceSm
                anchors.horizontalCenter: parent.horizontalCenter
                width: root.contentWidth
                font.weight: Font.DemiBold
                role: NexusLabel.Role.Secondary
                Accessible.role: Accessible.Heading
                text: Phrases.day(section.section)
            }
        }

        delegate: Holder {}
    }

    component Holder: FocusScope {
        id: holder

        required property int index
        required property string time
        required property string command
        required property string error
        required property bool completed
        required property var counts
        required property var changes
        readonly property alias item: row

        width: ListView.view.width
        height: row.height + Theme.spaceSm

        HistoryRow {
            id: row

            focus: true
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.contentWidth
            height: implicitHeight
            time: holder.time
            command: holder.command
            error: holder.error
            completed: holder.completed
            counts: holder.counts
            changes: holder.changes
            expanded: root.toggledRows[holder.index] ?? root.history.filter.length > 0
            onToggled: root.toggledRows = Object.assign({}, root.toggledRows, {
                [holder.index]: !expanded
            })
            onActiveFocusChanged: {
                if (activeFocus)
                    holder.ListView.view.currentIndex = holder.index;
            }
        }
    }

    EmptyState {
        objectName: "historyEmpty"
        anchors.centerIn: parent
        width: root.contentWidth
        visible: root.history.count === 0 && !root.history.loading
        symbol: root.history.total > 0 ? "edit-find-symbolic" : "view-history-symbolic"
        title: root.history.total > 0 ? qsTr("Nothing found") : qsTr("No history yet")
        text: root.history.total > 0 ? qsTr("No package with this name was installed, updated or removed.") : qsTr("The system's log has no installed or removed packages.")
    }

    NexusLabel {
        anchors.centerIn: parent
        visible: root.history.loading && root.history.total === 0
        role: NexusLabel.Role.Secondary
        text: qsTr("Reading the log…")
    }
}
