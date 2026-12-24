import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Shows the pictures of an application as large as the window allows.
OverlayItem {
    id: root

    property var pictures: []
    property int index: 0

    readonly property var current: pictures[index]

    function showPicture(which: int): void {
        index = which;
        show();
        closeButton.forceActiveFocus(Qt.PopupFocusReason);
    }

    function step(by: int): void {
        index = Math.max(0, Math.min(pictures.length - 1, index + by));
    }

    scrim: 0.7
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)

    Item {
        objectName: "screenshotViewer"
        anchors.fill: parent
        anchors.margins: Theme.spaceMd

        Accessible.role: Accessible.Dialog
        Accessible.name: root.current?.caption || qsTr("Screenshot")

        RemoteImage {
            id: picture

            anchors.fill: parent
            anchors.bottomMargin: bar.height + Theme.spaceMd
            radius: Theme.radiusMd
            // Not before somebody asks for the large picture.
            source: root.open && root.current ? root.current.picture : ""
            opacity: status === RemoteImage.Ready ? 1 : 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }
        }

        NexusLabel {
            anchors.centerIn: picture
            visible: picture.status === RemoteImage.Loading || picture.status === RemoteImage.Failed
            color: "#ffffff"
            text: picture.status === RemoteImage.Failed ? qsTr("The picture could not be loaded") : qsTr("Loading")
        }

        Item {
            id: bar

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            width: Math.min(parent.width, controls.implicitWidth + 2 * Theme.spaceSm)
            height: Theme.controlHeight + 2 * Theme.spaceSm

            MouseArea {
                anchors.fill: parent
            }

            GlassSurface {
                anchors.fill: parent
                elevation: 2
            }

            RowLayout {
                id: controls

                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                spacing: Theme.spaceSm

                NexusIconButton {
                    enabled: root.index > 0
                    symbol: "go-previous-symbolic"
                    text: qsTr("Previous")
                    onClicked: root.step(-1)
                }

                NexusLabel {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 420
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                    text: qsTr("%1 of %2").arg(root.index + 1).arg(root.pictures.length) + (root.current?.caption ? "  " + root.current.caption : "")
                }

                NexusIconButton {
                    enabled: root.index < root.pictures.length - 1
                    symbol: "go-next-symbolic"
                    text: qsTr("Next")
                    onClicked: root.step(1)
                }

                NexusIconButton {
                    id: closeButton

                    objectName: "closeViewer"
                    symbol: "window-close-symbolic"
                    text: qsTr("Close")
                    onClicked: root.close()
                }
            }
        }
    }
}
