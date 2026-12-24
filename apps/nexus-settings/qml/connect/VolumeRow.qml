import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.System
import Nexus.Settings

// Mute button, volume slider and the volume in percent.
RowLayout {
    id: root

    required property NexusService service
    // What the volume belongs to, for screen readers.
    property string subject
    property real volume: 0
    property bool muted: false
    property real maximum: 1
    property bool microphone: false

    readonly property string level: {
        if (muted || volume <= 0)
            return "muted";
        return volume < 0.34 ? "low" : volume < 0.67 ? "medium" : "high";
    }

    signal volumeEdited(real volume)
    signal muteEdited(bool muted)

    Layout.fillWidth: true
    spacing: Theme.spaceSm

    NexusIconButton {
        objectName: "mute"
        // Lines the symbol up with the texts above.
        Layout.leftMargin: -11
        symbol: (root.microphone ? "microphone-sensitivity-" : "audio-volume-") + root.level + "-symbolic"
        text: root.muted ? qsTr("Unmute %1").arg(root.subject) : qsTr("Mute %1").arg(root.subject)
        onClicked: root.muteEdited(!root.muted)
    }

    ServiceSlider {
        id: slider

        objectName: "volume"
        Layout.fillWidth: true
        Layout.minimumWidth: 80
        accessibleName: qsTr("Volume of %1").arg(root.subject)
        service: root.service
        serviceValue: root.volume
        to: root.maximum
        onEdited: value => root.volumeEdited(value)

        // Mark at 100 % when the slider goes further.
        Rectangle {
            visible: root.maximum > 1
            x: slider.leftPadding + (slider.availableWidth - 20) / root.maximum + 10 - width / 2
            y: slider.height / 2 + 8
            width: 2
            height: 6
            radius: 1
            color: Theme.colors.controlBorder
        }
    }

    NexusLabel {
        objectName: "volumeText"
        Layout.preferredWidth: 48
        horizontalAlignment: Text.AlignRight
        role: NexusLabel.Role.Secondary
        text: root.muted ? qsTr("Muted") : qsTr("%1 %").arg(Math.round(slider.value * 100))
        wrapMode: Text.NoWrap
    }
}
