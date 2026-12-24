import QtQuick
import Nexus.UI

FocusScope {
    id: root

    property string text: ""
    property string icon: ""
    property bool checkable: false
    property bool checked: false
    property bool expandable: false
    property bool expanded: false
    property bool indented: false
    property bool shown: true
    // The user steers with the keyboard, so the focus must be visible.
    property bool focusShown: true
    // Draws a line above.
    property bool startsSection: false

    readonly property int rowHeight: 34
    readonly property int sectionSpace: startsSection ? Theme.spaceSm + 1 : 0

    signal picked
    signal hovered
    signal expandRequested(open: bool)

    height: shown ? rowHeight + sectionSpace : 0
    opacity: shown ? 1 : 0
    visible: opacity > 0
    activeFocusOnTab: true
    clip: height < rowHeight

    Accessible.role: checkable ? Accessible.CheckBox : Accessible.MenuItem
    Accessible.name: text
    Accessible.checkable: checkable
    Accessible.checked: checked
    Accessible.focusable: true
    Accessible.focused: activeFocus
    Accessible.onPressAction: root.picked()

    Keys.onReturnPressed: picked()
    Keys.onEnterPressed: picked()
    Keys.onSpacePressed: picked()
    Keys.onRightPressed: event => {
        event.accepted = expandable;
        if (expandable) {
            expandRequested(true);
        }
    }
    Keys.onLeftPressed: event => {
        event.accepted = expandable && expanded;
        if (event.accepted) {
            expandRequested(false);
        }
    }

    Behavior on height {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }
    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationNormal
        }
    }

    Rectangle {
        visible: root.startsSection
        y: Math.floor(Theme.spaceSm / 2)
        x: Theme.spaceSm
        width: parent.width - 2 * Theme.spaceSm
        height: 1
        color: Theme.colors.border
    }

    Rectangle {
        id: row

        readonly property bool focused: root.activeFocus && root.focusShown

        y: root.sectionSpace
        width: parent.width
        height: root.rowHeight
        radius: Theme.radiusMd
        color: Qt.alpha(Theme.colors.accent, pointer.pressed ? 0.24 : pointer.containsMouse || focused ? 0.14 : 0)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }

        // The mark of a checked entry, for example the active window.
        Rectangle {
            visible: root.checkable
            x: Theme.spaceSm + (root.indented ? Theme.spaceMd : 0) + (18 - width) / 2
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            radius: 4
            color: root.checked ? Theme.colors.accent : "transparent"
            border.width: root.checked ? 0 : 1
            border.color: Theme.colors.controlBorder
        }

        TaskIcon {
            visible: !root.checkable && root.icon !== ""
            x: Theme.spaceSm
            anchors.verticalCenter: parent.verticalCenter
            width: 18
            height: 18
            resolution: 18
            icon: root.icon
            tint: Theme.colors.textPrimary
        }

        NexusLabel {
            anchors.left: parent.left
            anchors.leftMargin: 2 * Theme.spaceSm + 18 + (root.indented ? Theme.spaceMd : 0)
            anchors.right: chevron.left
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            elide: Text.ElideRight
            wrapMode: Text.NoWrap
            maximumLineCount: 1
            Accessible.ignored: true
        }

        // An arrow of two strokes that turns when the entry opens.
        Item {
            id: chevron

            anchors.right: parent.right
            anchors.rightMargin: Theme.spaceSm
            anchors.verticalCenter: parent.verticalCenter
            width: root.expandable ? 12 : 0
            height: 12
            visible: root.expandable
            rotation: root.expanded ? 90 : 0

            Behavior on rotation {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }

            Rectangle {
                x: 3
                y: 3
                width: 7
                height: 1.5
                radius: 1
                rotation: 45
                color: Theme.colors.textSecondary
                antialiasing: true
            }
            Rectangle {
                x: 3
                y: 7.4
                width: 7
                height: 1.5
                radius: 1
                rotation: -45
                color: Theme.colors.textSecondary
                antialiasing: true
            }
        }

        MouseArea {
            id: pointer

            anchors.fill: parent
            hoverEnabled: true
            onPositionChanged: root.hovered()
            onClicked: root.picked()
        }

        FocusRing {
            shown: row.focused
            anchors.margins: 0
            radius: Theme.radiusMd
        }
    }
}
