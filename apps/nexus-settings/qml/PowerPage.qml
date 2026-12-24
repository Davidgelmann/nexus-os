pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    readonly property bool hasBattery: power.available && power.flag("HasBattery")
    readonly property int percentage: Math.round(power.number("Percentage"))
    readonly property bool low: hasBattery && percentage <= 10 && ["discharging", "empty"].includes(power.word("State"))
    readonly property var devices: power.list("Devices")
    // The parts of the computer's own battery are only of interest if there are
    // several.
    readonly property var ownBatteries: devices.filter(device => device.system)
    readonly property var listedDevices: [...(ownBatteries.length > 1 ? ownBatteries : []), ...devices.filter(device => !device.system)]
    // As a text it only changes when the profiles do. A new list would build the
    // control again and take its keyboard focus.
    readonly property string profileIds: power.list("Profiles").join(" ")
    readonly property var profiles: profileIds.split(" ").filter(id => id.length > 0).map((profile, index) => ({
                value: index,
                label: profileName(profile),
                id: profile
            }))
    readonly property string profile: power.word("Profile")
    readonly property bool hasProfiles: profile.length > 0 && profiles.length > 0

    function duration(seconds: real): string {
        const total = Math.round(seconds / 60);
        if (total < 1)
            return qsTr("less than a minute");
        const hours = Math.floor(total / 60);
        const minutes = total % 60;
        const hourText = hours === 1 ? qsTr("1 hour") : qsTr("%1 hours").arg(hours);
        const minuteText = minutes === 1 ? qsTr("1 minute") : qsTr("%1 minutes").arg(minutes);
        if (hours === 0)
            return minuteText;
        return minutes === 0 ? hourText : qsTr("%1 and %2").arg(hourText).arg(minuteText);
    }

    function stateText(): string {
        const untilEmpty = power.number("SecondsToEmpty");
        const untilFull = power.number("SecondsToFull");
        switch (power.word("State")) {
        case "charging":
            return untilFull > 0 ? qsTr("Charging, full in %1").arg(duration(untilFull)) : qsTr("Charging");
        case "discharging":
            return untilEmpty > 0 ? qsTr("On battery, %1 left").arg(duration(untilEmpty)) : qsTr("On battery");
        case "full":
            return qsTr("Fully charged");
        case "empty":
            return qsTr("Empty");
        case "pending-charge":
            return qsTr("Plugged in, not charging");
        default:
            return power.flag("OnBattery") ? qsTr("On battery") : qsTr("Plugged in");
        }
    }

    function deviceStateText(state: string): string {
        switch (state) {
        case "charging":
            return qsTr("Charging");
        case "full":
            return qsTr("Fully charged");
        case "empty":
            return qsTr("Empty");
        case "pending-charge":
            return qsTr("Not charging");
        default:
            return "";
        }
    }

    function batterySymbol(percent: real, charging: bool): string {
        const level = String(Math.max(0, Math.min(10, Math.round(percent / 10))) * 10).padStart(3, "0");
        return "battery-" + level + (charging ? "-charging" : "") + "-symbolic";
    }

    function kindName(kind: string): string {
        const names = {
            "battery": qsTr("Battery"),
            "ups": qsTr("Emergency power supply"),
            "mouse": qsTr("Mouse"),
            "keyboard": qsTr("Keyboard"),
            "phone": qsTr("Phone"),
            "tablet": qsTr("Tablet"),
            "headset": qsTr("Headset"),
            "headphones": qsTr("Headphones"),
            "speakers": qsTr("Speakers"),
            "gaming-input": qsTr("Game controller"),
            "pen": qsTr("Pen"),
            "touchpad": qsTr("Touchpad")
        };
        return names[kind] ?? qsTr("Device");
    }

    function kindSymbol(kind: string): string {
        const symbols = {
            "battery": "battery-100-symbolic",
            "ups": "battery-ups-symbolic",
            "mouse": "input-mouse-symbolic",
            "keyboard": "input-keyboard-symbolic",
            "phone": "smartphone-symbolic",
            "tablet": "input-tablet-symbolic",
            "headset": "audio-headset-symbolic",
            "headphones": "audio-headphones-symbolic",
            "speakers": "audio-speakers-symbolic",
            "gaming-input": "input-gamepad-symbolic",
            "pen": "input-tablet-symbolic",
            "touchpad": "input-touchpad-symbolic"
        };
        return symbols[kind] ?? "battery-100-symbolic";
    }

    function profileName(id: string): string {
        const names = {
            "power-saver": qsTr("Power saver"),
            "balanced": qsTr("Balanced"),
            "performance": qsTr("Performance")
        };
        return names[id] ?? id;
    }

    function profileText(id: string): string {
        const texts = {
            "power-saver": qsTr("Lasts longest on battery. Demanding programs run slower."),
            "balanced": qsTr("Full speed when it is needed, saves energy otherwise."),
            "performance": qsTr("Fastest. Uses more energy, and the fan can be louder.")
        };
        return texts[id] ?? "";
    }

    function chooseProfile(index: int): void {
        power.write("Profile", profiles[index].id);
    }

    objectName: "powerPage"
    title: qsTr("Power")

    ServiceClient {
        id: power

        service: "Power"
    }

    MessageBanner {
        objectName: "powerError"
        Layout.fillWidth: true
        error: true
        text: power.error
        onDismissed: power.error = ""
    }

    ServiceNotice {
        client: power
        symbol: "battery-missing-symbolic"
        missingText: qsTr("The battery, power profile and brightness cannot be shown.")
        unavailableTitle: qsTr("Battery information is not available")
        unavailableText: qsTr("The UPower service, which reads the batteries, is not running.")
    }

    ConnectCard {
        objectName: "batteryCard"
        visible: power.available

        RowLayout {
            Layout.fillWidth: true
            visible: root.hasBattery
            spacing: Theme.spaceMd

            NexusSymbol {
                name: root.batterySymbol(root.percentage, power.word("State") === "charging")
                size: 48
                color: root.low ? Theme.colors.danger : Theme.colors.accent
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                NexusLabel {
                    objectName: "batteryPercentage"
                    Layout.fillWidth: true
                    role: NexusLabel.Role.Title
                    text: qsTr("%1 %").arg(root.percentage)
                }

                NexusLabel {
                    objectName: "batteryState"
                    Layout.fillWidth: true
                    role: NexusLabel.Role.Secondary
                    text: root.stateText()
                }
            }
        }

        NexusProgressBar {
            Layout.fillWidth: true
            visible: root.hasBattery
            to: 100
            value: root.percentage
            accessibleName: qsTr("Battery charge")
        }

        NexusLabel {
            objectName: "batteryLow"
            Layout.fillWidth: true
            visible: root.low
            color: Theme.colors.danger
            text: qsTr("The battery is almost empty. Connect the charger or save your work.")
        }

        NexusListItem {
            objectName: "noBattery"
            Layout.fillWidth: true
            visible: !root.hasBattery
            flat: true
            symbol: "battery-missing-symbolic"
            symbolColor: Theme.colors.textSecondary
            text: qsTr("This computer has no battery")
            subtitle: qsTr("It runs on mains power.")
        }
    }

    ConnectCard {
        objectName: "deviceCard"
        visible: power.available && root.listedDevices.length > 0
        title: root.ownBatteries.length > 1 ? qsTr("All batteries") : qsTr("Batteries of other devices")

        RowList {
            spacing: Theme.spaceSm

            Repeater {
                model: KeyedListModel {
                    key: "id"
                    rows: root.listedDevices
                }

                NexusListItem {
                    id: deviceRow

                    required property var entry

                    objectName: "battery:" + entry.id
                    width: parent?.width ?? 0
                    flat: true
                    symbol: root.kindSymbol(entry.kind)
                    text: entry.model.length > 0 ? entry.model : root.kindName(entry.kind)
                    subtitle: [entry.model.length > 0 ? root.kindName(entry.kind) : "", root.deviceStateText(entry.state)].filter(part => part.length > 0).join(", ")

                    NexusProgressBar {
                        visible: deviceRow.width > 420
                        implicitWidth: 120
                        to: 100
                        value: deviceRow.entry.percentage
                        accessibleName: qsTr("Charge of %1").arg(deviceRow.text)
                    }

                    NexusLabel {
                        Layout.preferredWidth: 48
                        horizontalAlignment: Text.AlignRight
                        wrapMode: Text.NoWrap
                        color: deviceRow.entry.percentage <= 10 && deviceRow.entry.state !== "charging" ? Theme.colors.danger : Theme.colors.textPrimary
                        text: qsTr("%1 %").arg(Math.round(deviceRow.entry.percentage))
                    }
                }
            }
        }
    }

    ConnectCard {
        id: profileCard

        readonly property int currentIndex: root.profiles.findIndex(option => option.id === root.profile)

        objectName: "profileCard"
        visible: power.ready
        title: qsTr("Power profile")

        SegmentedControl {
            objectName: "profileControl"
            Layout.fillWidth: true
            visible: root.hasProfiles && profileCard.width >= 440
            accessibleName: qsTr("Power profile")
            options: root.profiles
            currentValue: profileCard.currentIndex
            onSelected: value => root.chooseProfile(value)
        }

        NexusSelect {
            objectName: "profileSelect"
            Layout.fillWidth: true
            visible: root.hasProfiles && profileCard.width < 440
            accessibleName: qsTr("Power profile")
            options: root.profiles
            currentValue: profileCard.currentIndex
            onSelected: value => root.chooseProfile(value)
        }

        NexusLabel {
            objectName: "profileText"
            Layout.fillWidth: true
            visible: text.length > 0
            role: NexusLabel.Role.Secondary
            text: root.hasProfiles ? root.profileText(root.profile) : qsTr("Power profiles are not available. This computer's hardware does not support them, or the power profiles service is not running.")
        }
    }

    ConnectCard {
        objectName: "brightnessCard"
        visible: power.flag("HasBacklight")
        title: qsTr("Screen brightness")
        description: qsTr("Brightness of the built-in screen")

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            NexusSymbol {
                name: "brightness-low-symbolic"
                color: Theme.colors.textSecondary
            }

            ServiceSlider {
                id: brightness

                objectName: "brightness"
                Layout.fillWidth: true
                service: power
                serviceValue: power.number("Brightness")
                // Some screens go completely dark at 0.
                from: 0.05
                accessibleName: qsTr("Screen brightness")
                onEdited: value => power.write("Brightness", value)
            }

            NexusSymbol {
                name: "brightness-high-symbolic"
                color: Theme.colors.textSecondary
            }

            NexusLabel {
                Layout.preferredWidth: 48
                horizontalAlignment: Text.AlignRight
                role: NexusLabel.Role.Secondary
                wrapMode: Text.NoWrap
                text: qsTr("%1 %").arg(Math.round(brightness.value * 100))
            }
        }
    }
}
