pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.System
import Nexus.UI

// What is built in, and drivers that can be added.
NexusPage {
    id: root

    required property NexusService hardware

    readonly property var summary: hardware.values.Summary ?? {}
    readonly property var groups: {
        const names = [["gpu", qsTr("Graphics"), "video-display-symbolic"], ["network", qsTr("Network"), "network-wired-symbolic"], ["audio", qsTr("Sound"), "audio-card-symbolic"], ["storage", qsTr("Storage"), "drive-harddisk-symbolic"], ["usb-controller", qsTr("USB"), "drive-removable-media-usb-symbolic"]];
        const devices = hardware.ready ? hardware.values.Devices ?? [] : [];
        const known = names.map(name => name[0]);
        const result = names.map(name => ({
                    label: name[1],
                    symbol: name[2],
                    devices: devices.filter(device => device.class === name[0])
                }));
        // Classes that a newer service adds belong here too.
        result.push({
            label: qsTr("Other"),
            symbol: "device-notifier-symbolic",
            devices: devices.filter(device => !known.includes(device.class))
        });
        return result.filter(group => group.devices.length > 0);
    }

    property var drivers: []
    // "", "searching", "done" or "failed"
    property string driverState
    property string driverProblem
    // The package being installed, and its job once the service named it.
    property string installing
    property string job
    property real fraction: -1
    property string stage
    // A job can finish before the call that started it returns.
    property var earlyResults: ({})
    property string message
    property bool messageIsError: false

    function report(text: string, isError: bool): void {
        message = text;
        messageIsError = isError;
    }

    function findDrivers(): void {
        if (!hardware.ready || driverState === "searching")
            return;
        driverState = "searching";
        hardware.call("ListDrivers", [], (result, error) => {
            root.drivers = error ? [] : result ?? [];
            root.driverState = error ? "failed" : "done";
            root.driverProblem = error ? Format.problem(qsTr("Drivers could not be listed."), error.name, error.message) : "";
        });
    }

    function refresh(): void {
        hardware.call("Refresh", [], (result, error) => {
            if (error)
                root.report(Format.problem(qsTr("The devices could not be read again."), error.name, error.message), true);
        });
        findDrivers();
    }

    function install(packageName: string): void {
        message = "";
        installing = packageName;
        job = "";
        fraction = -1;
        stage = "";
        earlyResults = {};
        hardware.call("InstallDriver", [packageName], (result, error) => {
            if (error) {
                root.finish(false, error.name, error.message);
                return;
            }
            root.job = result;
            const early = root.earlyResults[result];
            if (early)
                root.finish(early[1], early[2], early[3]);
        });
    }

    function finish(success: bool, error: string, details: string): void {
        const packageName = installing;
        installing = "";
        job = "";
        const name = error.split(".").pop();
        if (success) {
            report(qsTr("%1 is installed. Restart the computer to use it.").arg(packageName), false);
            findDrivers();
        } else if (name === "NotAuthorized" || name === "Cancelled") {
            // The person changed their mind, which is not a fault.
            report(qsTr("Nothing was installed, because permission was not given."), false);
        } else {
            report(Format.problem(qsTr("%1 could not be installed.").arg(packageName), name, details), true);
        }
    }

    title: qsTr("Hardware")

    onVisibleChanged: {
        if (visible && driverState === "")
            findDrivers();
    }

    Connections {
        target: root.hardware

        function onReadyChanged(): void {
            if (root.hardware.ready) {
                if (root.visible)
                    root.findDrivers();
            } else {
                root.driverState = "";
                if (root.installing !== "")
                    root.finish(false, "", qsTr("The hardware service stopped."));
            }
        }

        function onSignalReceived(name: string, details: list<var>): void {
            if (root.installing === "")
                return;
            if (name === "JobProgress" && details[0] === root.job) {
                root.fraction = details[1];
                root.stage = details[2];
            } else if (name === "JobFinished") {
                if (root.job === "")
                    root.earlyResults[details[0]] = [...details];
                else if (details[0] === root.job)
                    root.finish(details[1], details[2], details[3]);
            }
        }
    }

    MessageBanner {
        Layout.fillWidth: true
        objectName: "hardwareMessage"
        text: root.message
        error: root.messageIsError
        onDismissed: root.message = ""
    }

    NexusCard {
        Layout.fillWidth: true
        visible: !root.hardware.ready
        objectName: "hardwareMissing"

        EmptyState {
            Layout.fillWidth: true
            symbol: "computer-fail-symbolic"
            title: qsTr("The hardware service is not available")
            text: qsTr("Devices and drivers cannot be shown until it runs again. This page updates by itself.")
        }
    }

    NexusCard {
        Layout.fillWidth: true
        visible: root.hardware.ready

        CardHeader {
            symbol: "computer-symbolic"
            text: qsTr("This computer")

            NexusIconButton {
                objectName: "refreshHardware"
                symbol: "view-refresh-symbolic"
                text: qsTr("Read again")
                enabled: root.driverState !== "searching" && root.installing === ""
                onClicked: root.refresh()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            InfoRow {
                label: qsTr("Name")
                value: root.summary.hostname ?? ""
            }

            InfoRow {
                label: qsTr("Model")
                value: [root.summary.vendor, root.summary.model].filter(part => part).join(" ")
            }

            InfoRow {
                label: qsTr("Processor")
                value: root.summary.cpuModel ? qsTr("%1, %2 threads").arg(root.summary.cpuModel).arg(root.summary.cpuThreads) : ""
            }

            InfoRow {
                label: qsTr("Memory")
                value: root.summary.memoryBytes ? Format.memory(root.summary.memoryBytes) : ""
            }

            InfoRow {
                label: qsTr("Architecture")
                value: root.summary.architecture ?? ""
            }

            InfoRow {
                label: qsTr("Kernel")
                value: root.summary.kernel ?? ""
            }

            InfoRow {
                label: qsTr("Firmware")
                value: root.summary.firmwareVersion ?? ""
            }

            InfoRow {
                label: qsTr("Virtual machine")
                value: root.summary.virtualization ?? ""
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true
        visible: root.hardware.ready
        objectName: "driverCard"

        CardHeader {
            symbol: "download-symbolic"
            text: qsTr("Additional drivers")
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: text.length > 0
            role: NexusLabel.Role.Secondary
            text: root.driverState === "searching" ? qsTr("Looking for drivers…") : root.driverState === "failed" ? root.driverProblem : root.driverState === "done" && root.drivers.length === 0 ? qsTr("This computer needs no additional drivers.") : ""
        }

        NexusProgressBar {
            Layout.fillWidth: true
            visible: root.driverState === "searching"
            indeterminate: true
            accessibleName: qsTr("Looking for drivers")
        }

        NexusButton {
            visible: root.driverState === "failed"
            text: qsTr("Try again")
            onClicked: root.findDrivers()
        }

        Repeater {
            model: root.drivers

            ColumnLayout {
                id: driver

                required property var modelData
                readonly property bool busy: root.installing === modelData.package

                Layout.fillWidth: true
                spacing: Theme.spaceSm

                SettingRow {
                    Layout.fillWidth: true
                    text: [driver.modelData.vendor, driver.modelData.device].filter(part => part).join(" ") || driver.modelData.package
                    description: [driver.modelData.package, driver.modelData.recommended ? qsTr("recommended") : "", driver.modelData.free ? qsTr("open source") : qsTr("proprietary")].filter(part => part.length > 0).join(" · ")

                    NexusLabel {
                        visible: driver.modelData.installed
                        role: NexusLabel.Role.Secondary
                        text: qsTr("Installed")
                    }

                    NexusButton {
                        objectName: "install-" + driver.modelData.package
                        visible: !driver.modelData.installed
                        enabled: root.installing === "" && root.driverState === "done"
                        kind: driver.modelData.recommended ? NexusButton.Kind.Primary : NexusButton.Kind.Normal
                        text: driver.busy ? qsTr("Installing…") : qsTr("Install")
                        Accessible.name: qsTr("Install %1").arg(driver.modelData.package)
                        onClicked: root.install(driver.modelData.package)
                    }
                }

                NexusProgressBar {
                    Layout.fillWidth: true
                    visible: driver.busy
                    indeterminate: root.fraction < 0
                    value: Math.max(0, root.fraction)
                    accessibleName: qsTr("Installing %1").arg(driver.modelData.package)
                }

                NexusLabel {
                    Layout.fillWidth: true
                    visible: driver.busy && text.length > 0
                    role: NexusLabel.Role.Secondary
                    font.pixelSize: Theme.fontCaption
                    text: root.stage
                }
            }
        }
    }

    Repeater {
        model: root.groups

        NexusCard {
            id: group

            required property var modelData

            Layout.fillWidth: true

            CardHeader {
                symbol: group.modelData.symbol
                text: group.modelData.label
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceMd

                Repeater {
                    model: group.modelData.devices

                    RowLayout {
                        id: device

                        required property var modelData

                        Layout.fillWidth: true
                        spacing: Theme.spaceMd

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            NexusLabel {
                                Layout.fillWidth: true
                                text: device.modelData.model || qsTr("Unknown device")
                            }

                            NexusLabel {
                                Layout.fillWidth: true
                                role: NexusLabel.Role.Secondary
                                font.pixelSize: Theme.fontCaption
                                text: [device.modelData.vendor, (device.modelData.bus ?? "").toUpperCase()].filter(part => part).join(" · ")
                            }
                        }

                        NexusSymbol {
                            visible: device.modelData.driver === "" && device.modelData.class !== "other"
                            name: "dialog-warning-symbolic"
                            color: Theme.colors.danger
                        }

                        NexusLabel {
                            Layout.maximumWidth: 144
                            role: NexusLabel.Role.Secondary
                            text: device.modelData.driver || qsTr("No driver")
                        }
                    }
                }
            }
        }
    }
}
