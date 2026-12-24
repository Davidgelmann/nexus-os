import QtQuick
import Nexus.UI

// What a file does in both views: selection by mouse, double click, context
// menu, colours. The look is added by FileTile and FileRow.
Item {
    id: root

    required property int index
    required property string name
    required property url url
    required property string iconName
    required property string typeText
    required property string sizeText
    required property string modifiedText
    required property string version
    required property bool folder
    required property bool link
    required property bool hiddenFile
    required property bool picture
    required property bool selected
    required property bool cut

    // The keyboard is on this item and was used last.
    property bool showFocus: false

    default property alias content: holder.data

    signal pressed(int modifiers, bool menu)
    signal released(int modifiers)
    signal activated
    signal menuRequested(real x, real y)

    objectName: "file-" + index

    Accessible.role: Accessible.ListItem
    Accessible.name: name
    Accessible.description: folder ? typeText : typeText + ", " + sizeText
    Accessible.selectable: true
    Accessible.selected: selected
    Accessible.focusable: true
    Accessible.onPressAction: activated()

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusMd
        color: root.selected ? Theme.colors.accentSubtle : Qt.alpha(Theme.colors.surfaceHover, mouse.containsMouse ? 0.7 : 0)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: root.showFocus
        radius: Theme.radiusMd
        color: "transparent"
        border.width: 2
        border.color: Theme.colors.focus
    }

    Item {
        id: holder

        anchors.fill: parent
        opacity: root.cut ? 0.45 : root.hiddenFile ? 0.65 : 1

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }
    }

    MouseArea {
        id: mouse

        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: event => root.pressed(event.modifiers, event.button === Qt.RightButton)
        onClicked: event => {
            if (event.button === Qt.RightButton)
                root.menuRequested(event.x, event.y);
            else
                root.released(event.modifiers);
        }
        onDoubleClicked: event => {
            if (event.button === Qt.LeftButton && (event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) === 0)
                root.activated();
        }
    }
}
