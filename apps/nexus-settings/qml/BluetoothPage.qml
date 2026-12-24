pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    readonly property bool on: bluetooth.available && bluetooth.flag("Enabled")
    readonly property var devices: bluetooth.list("Devices")
    readonly property var pairedDevices: devices.filter(device => device.paired)
    // By name, because the order by signal changes all the time.
    readonly property var foundDevices: devices.filter(device => !device.paired).sort((a, b) => (hasName(b) - hasName(a)) || deviceName(a).localeCompare(deviceName(b)) || a.address.localeCompare(b.address))

    // What is running for each device, by address: "pair", "connect",
    // "disconnect" or "remove".
    property var running: ({})
    readonly property bool wantsDiscovery: visible && on
    property bool discoveryStarted: false

    // BlueZ uses the address with dashes when a device has not sent a name.
    function hasName(device: var): bool {
        return device.name.length > 0 && device.name.replace(/-/g, ":").toUpperCase() !== device.address.toUpperCase();
    }

    function deviceName(device: var): string {
        return hasName(device) ? device.name : device.address;
    }

    function deviceSymbol(icon: string): string {
        const symbols = {
            "audio-headset": "audio-headset-symbolic",
            "audio-headphones": "audio-headphones-symbolic",
            "audio-card": "audio-speakers-symbolic",
            "input-keyboard": "input-keyboard-symbolic",
            "input-mouse": "input-mouse-symbolic",
            "input-gaming": "input-gamepad-symbolic",
            "input-tablet": "input-tablet-symbolic",
            "phone": "smartphone-symbolic",
            "computer": "computer-symbolic",
            "printer": "printer-symbolic",
            "camera-photo": "camera-photo-symbolic",
            "camera-video": "camera-video-symbolic",
            "video-display": "video-display-symbolic"
        };
        return symbols[icon] ?? "network-bluetooth-symbolic";
    }

    function deviceStatus(device: var): string {
        switch (running[device.address]) {
        case "pair":
            return qsTr("Pairing…");
        case "connect":
            return qsTr("Connecting…");
        case "disconnect":
            return qsTr("Disconnecting…");
        case "remove":
            return qsTr("Removing…");
        }
        if (!device.paired)
            return hasName(device) ? qsTr("Not paired") : qsTr("Has not sent a name yet");
        const status = device.connected ? qsTr("Connected") : qsTr("Not connected");
        return device.battery >= 0 ? qsTr("%1, battery %2 %").arg(status).arg(device.battery) : status;
    }

    function start(task: string, method: string, device: var, failure: string): void {
        const address = device.address;
        running = Object.assign({}, running, {
            [address]: task
        });
        bluetooth.run(method, [address], failure.arg(deviceName(device)), () => {
            const others = Object.assign({}, running);
            delete others[address];
            running = others;
        });
    }

    function updateDiscovery(): void {
        if (wantsDiscovery && !discoveryStarted) {
            discoveryStarted = true;
            bluetooth.call("StartDiscovery", [], (result, problem) => {
                if (problem && problem.name !== "Busy")
                    bluetooth.error = bluetooth.describe(qsTr("Could not search for devices."), problem.name, problem.message);
            });
        } else if (!wantsDiscovery && discoveryStarted) {
            discoveryStarted = false;
            // Without the adapter there is nothing left to stop.
            if (on)
                bluetooth.call("StopDiscovery", [], () => {});
        }
    }

    objectName: "bluetoothPage"
    title: qsTr("Bluetooth")
    onWantsDiscoveryChanged: discoveryDelay.restart()

    ServiceClient {
        id: bluetooth

        service: "Bluetooth"
        onReadyChanged: {
            if (ready)
                return;
            root.running = ({});
            root.discoveryStarted = false;
            pairingDialog.requests = [];
            pairingDialog.close();
        }
        onSignalReceived: (name, signalArguments) => {
            if (name === "PairingRequested")
                pairingDialog.add(signalArguments[0], signalArguments[1], signalArguments[2]);
            else if (name === "PairingEnded")
                pairingDialog.finish(signalArguments[0]);
        }
    }

    // Moving through the pages must not switch the search on and off.
    Timer {
        id: discoveryDelay

        interval: 250
        onTriggered: root.updateDiscovery()
    }

    MessageBanner {
        objectName: "bluetoothError"
        Layout.fillWidth: true
        error: true
        text: bluetooth.error
        onDismissed: bluetooth.error = ""
    }

    ServiceNotice {
        client: bluetooth
        symbol: "network-bluetooth-inactive-symbolic"
        missingText: qsTr("Bluetooth devices cannot be shown or changed.")
        unavailableTitle: qsTr("No Bluetooth adapter found")
        unavailableText: qsTr("This computer has no Bluetooth, or it is turned off in the firmware. You can also plug in a USB adapter.")
    }

    ConnectCard {
        visible: bluetooth.available

        SwitchRow {
            switchName: "bluetoothSwitch"
            service: bluetooth
            serviceValue: bluetooth.flag("Enabled")
            text: qsTr("Bluetooth")
            description: root.on ? "" : qsTr("Turn on to use wireless headphones, keyboards, mice and other devices")
            onEdited: on => bluetooth.write("Enabled", on)
        }

        SwitchRow {
            switchName: "discoverableSwitch"
            visible: root.on
            service: bluetooth
            serviceValue: bluetooth.flag("Discoverable")
            text: qsTr("Visible to other devices")
            description: qsTr("Only needed when you start pairing on the other device")
            onEdited: on => bluetooth.write("Discoverable", on)
        }
    }

    ConnectCard {
        objectName: "pairedCard"
        visible: root.on && root.pairedDevices.length > 0
        title: qsTr("My devices")

        RowList {
            Repeater {
                model: KeyedListModel {
                    key: "address"
                    rows: root.pairedDevices
                }

                NexusListItem {
                    id: pairedRow

                    required property var entry
                    readonly property bool waiting: root.running[entry.address] !== undefined

                    objectName: "device:" + entry.address
                    width: parent?.width ?? 0
                    flat: true
                    symbol: root.deviceSymbol(entry.icon)
                    symbolColor: entry.connected ? Theme.colors.accent : Theme.colors.textPrimary
                    text: root.deviceName(entry)
                    subtitle: root.deviceStatus(entry)

                    NexusButton {
                        objectName: "connectDevice"
                        enabled: !pairedRow.waiting
                        text: pairedRow.entry.connected ? qsTr("Disconnect") : qsTr("Connect")
                        Accessible.name: text + " " + pairedRow.text
                        onClicked: {
                            if (pairedRow.entry.connected)
                                root.start("disconnect", "Disconnect", pairedRow.entry, qsTr("Could not disconnect %1."));
                            else
                                root.start("connect", "Connect", pairedRow.entry, qsTr("Could not connect %1. Check that it is on and nearby."));
                        }
                    }

                    NexusIconButton {
                        objectName: "removeDevice"
                        enabled: !pairedRow.waiting
                        symbol: "edit-delete-symbolic"
                        text: qsTr("Remove %1").arg(pairedRow.text)
                        onClicked: removeDialog.ask(pairedRow.entry)
                    }
                }
            }
        }
    }

    ConnectCard {
        objectName: "foundCard"
        visible: root.on
        title: qsTr("Devices nearby")
        description: qsTr("Turn on pairing mode on the device, then choose it here")
        actions: [
            NexusIconButton {
                objectName: "searchAgain"
                enabled: !bluetooth.flag("Discovering")
                symbol: "view-refresh-symbolic"
                text: qsTr("Search again")
                onClicked: {
                    root.discoveryStarted = false;
                    root.updateDiscovery();
                }
            }
        ]

        NexusProgressBar {
            Layout.fillWidth: true
            Layout.preferredHeight: 3
            opacity: bluetooth.flag("Discovering") ? 1 : 0
            indeterminate: bluetooth.flag("Discovering")
            accessibleName: qsTr("Searching for devices")

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: root.foundDevices.length === 0
            role: NexusLabel.Role.Secondary
            text: bluetooth.flag("Discovering") ? qsTr("Searching for devices…") : qsTr("No new devices found.")
        }

        RowList {
            Layout.leftMargin: -12
            Layout.rightMargin: -12

            Repeater {
                model: KeyedListModel {
                    key: "address"
                    rows: root.foundDevices
                }

                NexusListItem {
                    id: foundRow

                    required property var entry
                    readonly property bool pairing: root.running[entry.address] === "pair"

                    objectName: "device:" + entry.address
                    width: parent?.width ?? 0
                    symbol: root.deviceSymbol(entry.icon)
                    text: root.deviceName(entry)
                    subtitle: root.deviceStatus(entry)
                    onClicked: {
                        if (!pairing)
                            root.start("pair", "Pair", entry, qsTr("Could not pair with %1. Check that it is in pairing mode."));
                    }

                    NexusButton {
                        objectName: "cancelPairing"
                        visible: foundRow.pairing
                        text: qsTr("Cancel")
                        Accessible.name: qsTr("Cancel pairing with %1").arg(foundRow.text)
                        onClicked: bluetooth.run("CancelPairing", [foundRow.entry.address], qsTr("Pairing could not be cancelled."), null)
                    }
                }
            }
        }
    }

    NexusDialog {
        id: removeDialog

        property var device: null

        function ask(target: var): void {
            device = target;
            show();
        }

        objectName: "removeDialog"
        destructive: true
        title: qsTr("Remove %1?").arg(device ? root.deviceName(device) : "")
        text: qsTr("It is disconnected and forgotten. To use it again, you have to pair it again.")
        confirmText: qsTr("Remove")
        onAccepted: root.start("remove", "Remove", device, qsTr("Could not remove %1."))
    }

    PairingDialog {
        id: pairingDialog

        client: bluetooth
    }
}
