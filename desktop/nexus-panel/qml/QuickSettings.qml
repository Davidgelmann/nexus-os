pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI
import Nexus.ShellKit

// The most used settings. Everything that this computer or the running
// services do not have is left out.
PanelPopup {
    id: root

    readonly property list<string> profileNames: SystemState.profiles

    scope: "nexus-panel-quick-settings"
    alignEnd: true
    accessibleName: qsTr("Quick settings")
    initialFocus: wifiTile.visible ? wifiTile : bluetoothTile.visible ? bluetoothTile : quietTile
    onOpening: session.confirming = ""

    // A glyph or button, a slider and the value in per cent.
    component LevelRow: Item {
        id: row

        property real level: 0
        property string name
        property bool dimmed: false
        default property alias lead: leadSlot.data

        signal levelRequested(real level)

        implicitHeight: 36

        Item {
            id: leadSlot

            width: 36
            height: 36
        }

        QuickSlider {
            id: slider

            anchors.left: leadSlot.right
            anchors.leftMargin: Theme.spaceSm + 2
            anchors.right: percentage.left
            anchors.verticalCenter: parent.verticalCenter
            level: row.level
            dimmed: row.dimmed
            accessibleName: row.name
            onLevelRequested: level => row.levelRequested(level)
        }

        NexusLabel {
            id: percentage

            anchors.right: parent.right
            anchors.rightMargin: Theme.spaceXs
            anchors.verticalCenter: parent.verticalCenter
            width: 44
            text: qsTr("%1 %").arg(Math.round(slider.value * 100))
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            font.features: ({
                    "tnum": 1
                })
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.NoWrap
            Accessible.ignored: true
        }
    }

    Item {
        width: 360
        height: column.height + 2 * Theme.spaceMd

        Column {
            id: column

            x: Theme.spaceMd
            y: Theme.spaceMd
            width: parent.width - 2 * Theme.spaceMd
            spacing: Theme.spaceMd - 2

            NexusLabel {
                visible: SystemState.inSnapshot
                width: parent.width
                text: qsTr("You started a snapshot of the system. Changes to the system are lost at the next restart.")
                font.pixelSize: Theme.fontBody - 1
            }

            Grid {
                id: tiles

                readonly property real tileWidth: (width - spacing) / 2

                width: parent.width
                columns: 2
                spacing: Theme.spaceSm

                QuickTile {
                    id: wifiTile

                    visible: SystemState.hasWifi
                    width: tiles.tileWidth
                    glyph: SystemState.wifiEnabled ? "wifi-3" : "wifi-off"
                    text: qsTr("Wi-Fi")
                    active: SystemState.wifiEnabled
                    detail: !active ? qsTr("Off") : SystemState.networkType === "wifi" || SystemState.connecting ? SystemState.networkText : qsTr("On")
                    onClicked: SystemState.network.set("WifiEnabled", !active)
                }

                QuickTile {
                    id: bluetoothTile

                    visible: SystemState.hasBluetooth
                    width: tiles.tileWidth
                    glyph: "bluetooth"
                    text: qsTr("Bluetooth")
                    active: SystemState.bluetoothEnabled
                    detail: SystemState.bluetoothText
                    onClicked: SystemState.bluetooth.set("Enabled", !active)
                }

                QuickTile {
                    id: quietTile

                    width: tiles.tileWidth
                    glyph: active ? "bell-off" : "bell"
                    text: qsTr("Do not disturb")
                    active: ShellSettings.doNotDisturb
                    detail: active ? qsTr("On") : qsTr("Off")
                    onClicked: ShellSettings.doNotDisturb = !active
                }

                QuickTile {
                    width: tiles.tileWidth
                    glyph: "contrast"
                    text: qsTr("Appearance")
                    isSwitch: false
                    detail: ShellSettings.colorMode === Theme.Mode.System ? (Theme.dark ? qsTr("Automatic, dark") : qsTr("Automatic, light")) : Theme.dark ? qsTr("Dark") : qsTr("Light")
                    // The settings window owns this setting.
                    onClicked: {
                        root.open = false;
                        AppLauncher.launch("io.github.davidgelmann.NexusSettings");
                    }
                }
            }

            Column {
                visible: SystemState.hasAudio || SystemState.hasBrightness
                width: parent.width
                spacing: Theme.spaceXs

                LevelRow {
                    visible: SystemState.hasAudio
                    width: parent.width
                    level: SystemState.volume
                    dimmed: SystemState.muted
                    name: qsTr("Volume")
                    onLevelRequested: level => SystemState.setVolume(level)

                    IconButton {
                        glyph: SystemState.volumeGlyph
                        active: SystemState.muted
                        text: SystemState.muted ? qsTr("Unmute") : qsTr("Mute")
                        onClicked: SystemState.audio.set("Muted", !SystemState.muted)
                    }
                }

                LevelRow {
                    visible: SystemState.hasBrightness
                    width: parent.width
                    level: SystemState.brightness
                    name: qsTr("Brightness")
                    onLevelRequested: level => SystemState.setBrightness(level)

                    Glyph {
                        anchors.centerIn: parent
                        name: "sun"
                    }
                }
            }

            SegmentedControl {
                readonly property var labels: ({
                        "power-saver": qsTr("Saver"),
                        "balanced": qsTr("Balanced"),
                        "performance": qsTr("Fast")
                    })

                visible: root.profileNames.length > 1
                width: parent.width
                accessibleName: qsTr("Power profile")
                options: root.profileNames.map((name, index) => ({
                            value: index,
                            label: labels[name] ?? name
                        }))
                currentValue: root.profileNames.indexOf(SystemState.profile)
                onSelected: value => SystemState.power.set("Profile", root.profileNames[value])
            }

            Rectangle {
                visible: SystemState.hasBattery || session.visible
                width: parent.width
                height: 1
                color: Theme.colors.border
            }

            Row {
                visible: SystemState.hasBattery
                x: Theme.spaceXs
                spacing: Theme.spaceSm + 2

                BatteryGlyph {
                    anchors.verticalCenter: parent.verticalCenter
                    percentage: SystemState.percentage
                    charging: SystemState.charging
                }

                NexusLabel {
                    text: SystemState.batteryText
                    font.pixelSize: Theme.fontBody - 1
                    Accessible.name: qsTr("Battery %1").arg(text)
                }
            }

            SessionBar {
                id: session

                width: parent.width
                onFinished: root.open = false
            }
        }
    }
}
