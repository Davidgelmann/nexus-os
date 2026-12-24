import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// Small screenshot. Its width follows the picture once that is there.
T.AbstractButton {
    id: root

    property alias source: picture.source
    property string caption
    property real maximumWidth: 480

    readonly property bool failed: picture.status === RemoteImage.Failed

    width: Math.min(maximumWidth, height * (picture.aspectRatio > 0 ? picture.aspectRatio : 1.6))
    enabled: picture.status === RemoteImage.Ready
    focusPolicy: Qt.StrongFocus
    text: caption

    Accessible.role: Accessible.Button
    Accessible.name: failed ? qsTr("%1, not available").arg(caption) : caption
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    Behavior on width {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }
    }

    background: Rectangle {
        radius: Theme.radiusMd
        color: picture.status === RemoteImage.Ready ? "transparent" : Qt.alpha(Theme.colors.surfaceHover, 0.6)

        FocusRing {
            anchors.margins: 0
            shown: root.visualFocus
            z: 1
        }
    }

    contentItem: Item {
        RemoteImage {
            id: picture

            anchors.fill: parent
            visible: width > 0 && height > 0
            radius: Theme.radiusMd
            opacity: status === RemoteImage.Ready ? 1 : 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationSlow
                }
            }
        }

        NexusLabel {
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.spaceMd
            visible: picture.status !== RemoteImage.Ready
            horizontalAlignment: Text.AlignHCenter
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: root.failed ? qsTr("The picture could not be loaded") : qsTr("Loading")
        }
    }
}
