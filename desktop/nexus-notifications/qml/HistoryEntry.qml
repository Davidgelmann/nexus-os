import QtQuick
import Nexus.UI
import Nexus.ShellKit

// One row of the history: a heading for an application or a notification.
NotificationItem {
    id: root

    readonly property bool current: ListView.isCurrentItem

    entries: NotificationCenter.history
    bodyLines: 12
    padding: group ? Theme.spaceSm + 2 : Theme.spaceMd - 2
    buttonsInTabOrder: current
    height: implicitHeight

    Keys.onDeletePressed: entries.close(index)
    Keys.onReturnPressed: toggleOrActivate()
    Keys.onEnterPressed: toggleOrActivate()
    Keys.onSpacePressed: toggleOrActivate()

    // The reply field had the keyboard.
    onReplyingChanged: {
        if (!replying && current)
            forceActiveFocus(Qt.OtherFocusReason);
    }

    function toggleOrActivate(): void {
        // Return in the reply field also arrives here.
        if (replying)
            return;
        if (group)
            entries.setGroupExpanded(index, !groupExpanded);
        else
            activate();
    }

    Rectangle {
        z: -1
        anchors.fill: parent
        visible: !root.group
        radius: Theme.radiusMd + 2
        color: Theme.colors.textPrimary
        opacity: hover.hovered && root.defaultAction ? 0.09 : 0.05

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
    }

    FocusRing {
        anchors.margins: -1
        radius: Theme.radiusMd + 3
        shown: root.activeFocus
    }

    HoverHandler {
        id: hover
    }

    TapHandler {
        onTapped: {
            root.ListView.view.currentIndex = root.index;
            root.activate();
        }
    }
}
