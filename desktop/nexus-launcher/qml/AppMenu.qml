pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Nexus.UI
import Nexus.ShellKit

// What can be done with one application: open it, use an action from its
// desktop file, or keep it in the dock.
T.Menu {
    id: root

    property string app

    signal launched(string app, string action)

    // Set while the menu waits for its own closing animation.
    property var reopen: null
    property Item focusBefore: null

    function show(app: string, item: Item, position: point): void {
        // Qt ignores a request to open while the menu still fades out.
        if (root.visible) {
            root.reopen = () => root.show(app, item, position);
            root.close();
            return;
        }
        root.app = app;
        root.focusBefore = item.Window.activeFocusItem;
        root.popup(item, position, null);
        root.currentIndex = 0;
    }

    // Qt gives the focus back after the closing animation. What is typed until
    // then would be lost.
    onAboutToHide: {
        if (root.focusBefore)
            root.focusBefore.forceActiveFocus();
        root.focusBefore = null;
    }
    onClosed: {
        const reopen = root.reopen;
        root.reopen = null;
        if (reopen)
            reopen();
    }

    popupType: T.Popup.Item
    modal: true
    dim: false
    margins: Theme.spaceSm
    padding: Theme.spaceSm
    implicitWidth: Math.min(320, contentWidth + leftPadding + rightPadding)
    implicitHeight: contentHeight + topPadding + bottomPadding
    contentWidth: 224
    transformOrigin: T.Popup.TopLeft

    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.durationFast
        }
        NumberAnimation {
            property: "scale"
            from: 0.85
            to: 1
            duration: Theme.durationNormal
            easing.type: Easing.OutBack
        }
    }
    exit: Transition {
        NumberAnimation {
            property: "opacity"
            to: 0
            duration: Theme.durationFast
        }
    }

    background: ShellSurface {
        radius: Theme.radiusLg

        // This lies on the card, and KWin only blurs what is behind the
        // window. Glass would let the names of applications shine through.
        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusLg
            color: Theme.colors.surface
            border.width: 1
            border.color: Theme.colors.border
        }
    }

    contentItem: ListView {
        implicitHeight: contentHeight
        model: root.contentModel
        currentIndex: root.currentIndex
        interactive: contentHeight > height
        clip: interactive
        highlightMoveDuration: Theme.durationFast
        highlightMoveVelocity: -1
        highlightResizeDuration: 0

        highlight: Rectangle {
            radius: Theme.radiusMd
            color: Theme.colors.surfaceHover
        }
    }

    component Entry: T.MenuItem {
        id: entry

        implicitWidth: root.availableWidth
        implicitHeight: 36
        leftPadding: 12
        rightPadding: 12

        Accessible.role: Accessible.MenuItem
        Accessible.name: text

        contentItem: NexusLabel {
            text: entry.text
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            Accessible.ignored: true
        }
    }

    Entry {
        text: qsTr("Open")
        onTriggered: root.launched(root.app, "")
    }

    Entry {
        readonly property bool pinned: ShellSettings.pinnedApps.includes(root.app)

        text: pinned ? qsTr("Remove from dock") : qsTr("Keep in dock")
        onTriggered: ShellSettings.setPinned(root.app, !pinned)
    }

    // The actions go between the two above.
    Instantiator {
        model: AppCatalog.actions(root.app)

        delegate: Entry {
            required property var modelData

            text: modelData.label
            onTriggered: root.launched(root.app, modelData.id)
        }

        onObjectAdded: (index, object) => root.insertItem(index + 1, object as T.MenuItem)
        onObjectRemoved: (index, object) => root.removeItem(object as T.MenuItem)
    }
}
