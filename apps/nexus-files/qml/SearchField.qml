import QtQuick
import Nexus.UI

// Search button that grows into a field. It filters the folder while typing.
Item {
    id: root

    property bool open: false
    property int openWidth: 220
    readonly property alias text: field.text

    // Typing ended. The owner moves the focus back to the files.
    signal finished

    function start(): void {
        open = true;
        field.forceActiveFocus(Qt.ShortcutFocusReason);
        field.selectAll();
    }

    function stop(): void {
        open = false;
        field.clear();
    }

    implicitWidth: open ? openWidth : Theme.controlHeight
    implicitHeight: Theme.controlHeight
    clip: true

    Behavior on implicitWidth {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }
    }

    NexusIconButton {
        objectName: "searchButton"
        visible: opacity > 0
        opacity: root.open ? 0 : 1
        enabled: !root.open
        symbol: "edit-find-symbolic"
        text: qsTr("Search this folder")
        onClicked: root.start()

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }
    }

    NexusTextField {
        id: field

        objectName: "searchField"
        width: parent.width
        visible: opacity > 0
        opacity: root.open ? 1 : 0
        enabled: root.open
        rightPadding: Theme.controlHeight
        symbol: "edit-find-symbolic"
        placeholderText: qsTr("Search this folder")
        // Enter and the arrow go on to the files that were found.
        onAccepted: root.finished()
        Keys.onDownPressed: root.finished()
        Keys.onEscapePressed: {
            root.stop();
            root.finished();
        }

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationFast
            }
        }

        NexusIconButton {
            anchors.right: parent.right
            anchors.rightMargin: Theme.spaceXs
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            symbol: "window-close-symbolic"
            symbolSize: 14
            text: qsTr("Close search")
            onClicked: {
                root.stop();
                root.finished();
            }
        }
    }
}
