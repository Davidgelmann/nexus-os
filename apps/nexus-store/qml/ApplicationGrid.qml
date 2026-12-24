pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// Applications of a model in columns, below a title that scrolls with them.
GridView {
    id: root

    required property ApplicationModel applications
    property string title
    property string subtitle
    property bool showBack: false
    // The ring would only distract somebody who uses the pointer.
    property bool keyboardUsed: false

    readonly property int margin: width < 500 ? Theme.spaceMd : Theme.spaceXl
    readonly property int usableWidth: Math.min(width - 2 * margin, 760)
    readonly property int columns: Math.max(1, Math.floor((usableWidth + Theme.spaceMd) / 300))
    readonly property int gap: 12

    signal opened(string key)
    signal back

    function openCurrent(): void {
        if (currentIndex >= 0)
            opened(applications.keyAt(currentIndex));
    }

    model: applications

    // Rows are as wide as the title, and the gap of the last column is outside.
    leftMargin: Math.round((width - usableWidth) / 2)
    rightMargin: leftMargin - gap
    topMargin: header ? 0 : margin
    bottomMargin: margin
    cellWidth: Math.floor((usableWidth + gap) / columns)
    cellHeight: 100 + gap
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    activeFocusOnTab: count > 0
    keyNavigationEnabled: true
    highlightFollowsCurrentItem: true
    highlightMoveDuration: Theme.durationNormal
    cacheBuffer: 300
    T.ScrollBar.vertical: NexusScrollBar {}

    Keys.onReturnPressed: openCurrent()
    Keys.onEnterPressed: openCurrent()
    Keys.onSpacePressed: openCurrent()

    Accessible.role: Accessible.List
    Accessible.name: title

    header: Item {
        width: root.usableWidth
        height: root.title.length > 0 ? heading.implicitHeight + root.margin + Theme.spaceLg : 4

        RowLayout {
            id: heading

            y: root.margin
            width: parent.width
            visible: root.title.length > 0
            spacing: Theme.spaceSm

            NexusIconButton {
                objectName: "listBack"
                Layout.leftMargin: -10
                visible: root.showBack
                symbol: "go-previous-symbolic"
                text: qsTr("Back")
                onClicked: root.back()
            }

            NexusLabel {
                Layout.fillWidth: true
                role: NexusLabel.Role.Title
                text: root.title
            }

            NexusLabel {
                Layout.alignment: Qt.AlignBaseline
                role: NexusLabel.Role.Secondary
                text: root.subtitle
            }
        }
    }

    delegate: Item {
        id: cell

        required property int index
        required property string key
        required property string name
        required property string summary
        required property string iconName
        required property string sources
        required property bool installed
        required property bool busy
        required property double fraction
        required property string released

        width: root.cellWidth
        height: root.cellHeight

        ApplicationTile {
            id: tile

            width: parent.width - root.gap
            height: parent.height - root.gap
            focusPolicy: Qt.ClickFocus
            key: cell.key
            name: cell.name
            summary: cell.summary
            iconName: cell.iconName
            sources: cell.sources
            installed: cell.installed
            busy: cell.busy
            fraction: cell.fraction
            released: cell.released
            onOpened: key => {
                root.currentIndex = cell.index;
                root.opened(key);
            }

            FocusRing {
                radius: Theme.radiusLg + 3
                shown: root.activeFocus && cell.GridView.isCurrentItem && root.keyboardUsed
            }
        }
    }

    Keys.onPressed: event => {
        keyboardUsed = true;
        event.accepted = false;
    }
    onActiveFocusChanged: {
        if (!activeFocus)
            keyboardUsed = false;
        else if (currentIndex < 0 && count > 0)
            currentIndex = 0;
    }

    // Lists appear instead of blinking when a page or a search fills them.
    populate: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.durationNormal
        }
    }
}
