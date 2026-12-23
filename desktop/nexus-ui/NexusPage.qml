import QtQuick
import QtQuick.Layouts

// Scrollable page with a title. Content width is capped to keep lines readable.
Flickable {
    id: root

    default property alias content: column.data
    property string title

    readonly property int maximumContentWidth: 760

    function scrollBy(distance: real): void {
        contentY = Math.max(0, Math.min(contentHeight - height, contentY + distance));
    }

    contentWidth: width
    contentHeight: Math.max(height, column.implicitHeight + 2 * Theme.spaceXl)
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

    ColumnLayout {
        id: column

        x: Theme.spaceXl
        y: Theme.spaceXl
        width: Math.min(root.width - 2 * Theme.spaceXl, root.maximumContentWidth)
        spacing: Theme.spaceLg

        NexusLabel {
            Layout.fillWidth: true
            visible: root.title.length > 0
            role: NexusLabel.Role.Title
            text: root.title
        }
    }
}
