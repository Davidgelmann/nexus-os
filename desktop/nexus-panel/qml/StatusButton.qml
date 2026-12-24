import QtQuick
import Nexus.UI

// Network, volume and battery in one button that opens quick settings.
PanelButton {
    id: root

    readonly property bool anything: SystemState.hasNetwork || SystemState.hasAudio || SystemState.hasBattery

    text: qsTr("Quick settings")
    tooltip: {
        const lines = [];
        if (SystemState.hasNetwork)
            lines.push(SystemState.networkText);
        if (SystemState.hasAudio)
            lines.push(SystemState.volumeText);
        if (SystemState.hasBattery)
            lines.push(qsTr("Battery %1").arg(SystemState.batteryText));
        return lines.length > 0 ? lines.join("\n") : text;
    }
    Accessible.description: anything ? tooltip : ""
    onScrolled: steps => {
        if (SystemState.hasAudio)
            SystemState.setVolume(SystemState.volume + 0.05 * steps);
    }

    contentItem: Row {
        spacing: Theme.spaceSm + 2

        Glyph {
            id: networkGlyph

            anchors.verticalCenter: parent.verticalCenter
            visible: SystemState.hasNetwork
            name: SystemState.networkGlyph

            SequentialAnimation on opacity {
                running: SystemState.connecting && Theme.durationNormal > 0
                loops: Animation.Infinite
                alwaysRunToEnd: true

                NumberAnimation {
                    to: 0.3
                    duration: 600
                    easing.type: Easing.InOutSine
                }
                NumberAnimation {
                    to: 1
                    duration: 600
                    easing.type: Easing.InOutSine
                }
            }
        }

        Glyph {
            anchors.verticalCenter: parent.verticalCenter
            visible: SystemState.hasAudio
            name: SystemState.volumeGlyph
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            visible: SystemState.hasBattery
            spacing: Theme.spaceXs + 1

            BatteryGlyph {
                anchors.verticalCenter: parent.verticalCenter
                percentage: SystemState.percentage
                charging: SystemState.charging
            }

            NexusLabel {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("%1 %").arg(Math.round(SystemState.percentage))
                font.pixelSize: Theme.fontCaption
                font.weight: Font.Medium
                Accessible.ignored: true
            }
        }

        Glyph {
            anchors.verticalCenter: parent.verticalCenter
            visible: !root.anything
            name: "controls"
        }
    }
}
