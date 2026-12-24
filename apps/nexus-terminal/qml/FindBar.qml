import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Search in the output, at the upper right of the terminal.
GlassSurface {
    id: root

    required property TerminalView view
    property bool open: false
    property bool notFound: false

    signal closed

    function show(): void {
        open = true;
        field.forceActiveFocus(Qt.ShortcutFocusReason);
        field.selectAll();
        view.searchText = field.text;
    }

    function close(): void {
        open = false;
        view.searchText = "";
        notFound = false;
        closed();
    }

    function find(backwards: bool): void {
        notFound = field.text.length > 0 && !view.findNext(backwards);
    }

    implicitWidth: 380
    implicitHeight: Theme.controlHeight + 2 * Theme.spaceSm
    radius: Theme.radiusLg
    elevation: 2
    tint: Qt.alpha(Theme.colors.surface, 0.86)
    enabled: open
    visible: opacity > 0
    opacity: open ? 1 : 0
    Keys.onEscapePressed: close()

    transform: Translate {
        y: root.open ? 0 : -Theme.spaceMd

        Behavior on y {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }
    }

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationNormal
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.spaceSm
        spacing: 2

        NexusTextField {
            id: field

            objectName: "findField"
            Layout.fillWidth: true
            Layout.minimumWidth: 80
            Layout.rightMargin: Theme.spaceXs
            symbol: "system-search-symbolic"
            placeholderText: qsTr("Find in output")
            invalid: root.notFound
            Accessible.description: root.notFound ? qsTr("Not found") : ""
            onTextChanged: {
                if (!root.open)
                    return;
                root.view.searchText = text;
                root.find(true);
            }
            Keys.onReturnPressed: event => root.find(!(event.modifiers & Qt.ShiftModifier))
            Keys.onEnterPressed: event => root.find(!(event.modifiers & Qt.ShiftModifier))
            Keys.onUpPressed: root.find(true)
            Keys.onDownPressed: root.find(false)

            NexusLabel {
                objectName: "notFound"
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                visible: root.notFound
                color: Theme.colors.danger
                font.pixelSize: Theme.fontCaption
                text: qsTr("Not found")
            }
        }

        NexusIconButton {
            symbol: "go-up-symbolic"
            text: qsTr("Find older")
            onClicked: root.find(true)
        }

        NexusIconButton {
            symbol: "go-down-symbolic"
            text: qsTr("Find newer")
            onClicked: root.find(false)
        }

        NexusIconButton {
            symbol: "window-close-symbolic"
            text: qsTr("Close")
            onClicked: root.close()
        }
    }
}
