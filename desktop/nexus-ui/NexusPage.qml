import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// Scrollable page with a title. Content width is capped to keep lines readable,
// and centred in a wide window.
// A page that is taller than its viewport takes keyboard focus, so it can be
// scrolled without a pointer even when it holds no controls.
Flickable {
    id: root

    default property alias content: column.data
    property string title

    readonly property int maximumContentWidth: 760
    readonly property int contentMargin: width < 500 ? Theme.spaceMd : Theme.spaceXl
    readonly property Item windowFocusItem: Window.activeFocusItem

    function scrollBy(distance: real): void {
        contentY = Math.max(0, Math.min(contentHeight - height, contentY + distance));
    }

    function holds(item: Item): bool {
        for (let ancestor = item?.parent; ancestor; ancestor = ancestor.parent)
            if (ancestor === column)
                return true;
        return false;
    }

    // Only keyboard focus scrolls. Moving a control between a mouse press and
    // its release would lose the click.
    onWindowFocusItemChanged: {
        const control = windowFocusItem as T.Control;
        if (!control?.visualFocus || !holds(control))
            return;
        const top = control.mapToItem(contentItem, 0, 0).y - Theme.spaceMd;
        const bottom = top + control.height + 2 * Theme.spaceMd;
        if (top < contentY || control.height > height)
            scrollBy(top - contentY);
        else if (bottom > contentY + height)
            scrollBy(bottom - contentY - height);
    }

    activeFocusOnTab: contentHeight > height
    Accessible.role: Accessible.Pane
    Accessible.name: title
    contentWidth: width
    contentHeight: Math.max(height, column.implicitHeight + 2 * root.contentMargin)
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    Keys.onPressed: event => {
        if (event.key === Qt.Key_PageDown) {
            root.scrollBy(root.height * 0.8);
            event.accepted = true;
        } else if (event.key === Qt.Key_PageUp) {
            root.scrollBy(-root.height * 0.8);
            event.accepted = true;
        }
    }
    Keys.onDownPressed: scrollBy(Theme.controlHeight)
    Keys.onUpPressed: scrollBy(-Theme.controlHeight)

    FocusRing {
        parent: root
        anchors.margins: 2
        radius: Theme.radiusMd
        shown: root.activeFocus
    }

    ColumnLayout {
        id: column

        x: (root.width - width) / 2
        y: root.contentMargin
        width: Math.min(root.width - 2 * root.contentMargin, root.maximumContentWidth)
        spacing: Theme.spaceLg

        NexusLabel {
            Layout.fillWidth: true
            visible: root.title.length > 0
            role: NexusLabel.Role.Title
            text: root.title
        }
    }
}
