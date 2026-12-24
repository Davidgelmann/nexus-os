pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.ShellKit
import Nexus.System
import Nexus.UI

// The computer at a glance, and what needs attention.
NexusPage {
    id: root

    required property SystemMonitor monitor
    required property StorageMonitor storage
    required property NexusService updates
    required property NexusService hardware
    required property NexusService recovery

    signal pageRequested(string page)

    readonly property bool narrow: width < 560
    readonly property var summary: hardware.ready ? hardware.values.Summary ?? {} : {}
    readonly property var mainDisk: storage.fileSystems.find(fs => fs.mountPoint === "/") ?? null
    readonly property var updateList: updates.values.Updates ?? []
    readonly property bool updatesKnown: updates.ready && updates.values.Available === true
    property string launchProblem

    // Each has symbol, text, detail, serious, and an action with its label.
    readonly property var warnings: {
        const result = [];
        for (const fs of storage.fileSystems) {
            if (!fs.readOnly && isNearlyFull(fs))
                result.push({
                    symbol: "drive-harddisk-symbolic",
                    text: qsTr("%1 is nearly full").arg(fs.mountPoint === "/" ? qsTr("The system disk") : fs.mountPoint),
                    detail: qsTr("%1 left. Empty the trash and the cache, or move files to another disk.").arg(Format.size(fs.available)),
                    serious: true,
                    label: qsTr("Free up space"),
                    action: "storage"
                });
        }
        for (const disk of storage.disks) {
            if (disk.failing)
                result.push({
                    symbol: "dialog-warning-symbolic",
                    text: qsTr("%1 reports a fault").arg(disk.name),
                    detail: qsTr("The disk may fail soon. Copy your files to another one."),
                    serious: true,
                    label: qsTr("Show"),
                    action: "storage"
                });
        }
        if (updatesKnown && updates.values.RebootRequired === true)
            result.push({
                symbol: "system-reboot-symbolic",
                text: qsTr("Restart to finish updating"),
                detail: qsTr("An installed update is used after the next restart."),
                serious: false,
                label: qsTr("Details"),
                action: "updates"
            });
        const missing = hardware.ready ? (hardware.values.Devices ?? []).filter(device => device.driver === "" && device.class !== "other") : [];
        if (missing.length > 0)
            result.push({
                symbol: "device-notifier-symbolic",
                text: missing.length === 1 ? qsTr("%1 has no driver").arg(deviceName(missing[0])) : qsTr("%1 devices have no driver").arg(missing.length),
                detail: qsTr("It may not work until a driver is installed."),
                serious: false,
                label: qsTr("Look for drivers"),
                action: "hardware"
            });
        if (recovery.ready && (recovery.values.BootedSnapshot ?? "") !== "")
            result.push({
                symbol: "backup-symbolic",
                text: qsTr("This is a snapshot"),
                detail: qsTr("Changes to the system are lost at the next restart."),
                serious: false,
                label: qsTr("Details"),
                action: "recovery"
            });
        if (recovery.ready && recovery.values.Supported === false)
            result.push({
                symbol: "backup-symbolic",
                text: qsTr("Snapshots do not work on this computer"),
                detail: recovery.values.UnsupportedReason || qsTr("The system cannot be set back after a problem."),
                serious: false,
                label: qsTr("Details"),
                action: "recovery"
            });
        if (recovery.ready && (recovery.values.PendingRestore ?? "") !== "")
            result.push({
                symbol: "document-revert-symbolic",
                text: qsTr("Restart to restore the snapshot"),
                detail: qsTr("The system goes back to it at the next restart."),
                serious: false,
                label: qsTr("Details"),
                action: "recovery"
            });
        return result;
    }

    // What the warnings above could not take into account.
    readonly property var unchecked: {
        const result = [];
        if (!updatesKnown)
            result.push(qsTr("updates"));
        if (!hardware.ready)
            result.push(qsTr("drivers"));
        if (!recovery.ready)
            result.push(qsTr("snapshots"));
        return result;
    }

    function isNearlyFull(fs: var): bool {
        // A tenth of a large disk is still plenty of space.
        return fs.available < fs.total * 0.1 && fs.available < 20e9;
    }

    function deviceName(device: var): string {
        return device.model || device.vendor || qsTr("A device");
    }

    function openUpdateCenter(): void {
        launchProblem = "";
        if (!AppLauncher.launch("io.github.davidgelmann.NexusUpdateCenter"))
            launchProblem = qsTr("The Update Center is not installed.");
    }

    function follow(action: string): void {
        if (action === "updates")
            openUpdateCenter();
        else
            pageRequested(action);
    }

    function batteryText(state: string): string {
        switch (state) {
        case "Charging":
            return qsTr("Charging");
        case "Discharging":
            return qsTr("On battery");
        case "Full":
            return qsTr("Fully charged");
        case "Not charging":
            return qsTr("Plugged in, not charging");
        default:
            return "";
        }
    }

    title: qsTr("Overview")

    // Read by then, and no longer of interest on the next visit.
    onVisibleChanged: {
        if (!visible)
            launchProblem = "";
    }

    Connections {
        target: AppLauncher
        // Other pages start programs too.
        enabled: root.visible

        // Installed, but it does not start.
        function onFailed(message: string): void {
            root.launchProblem = message;
        }
    }

    ComputerInfo {
        id: computer
    }

    MessageBanner {
        Layout.fillWidth: true
        objectName: "launchProblem"
        error: true
        text: root.launchProblem
        onDismissed: root.launchProblem = ""
    }

    NexusCard {
        Layout.fillWidth: true

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceMd

            Rectangle {
                Layout.alignment: Qt.AlignTop
                implicitWidth: 64
                implicitHeight: 64
                radius: Theme.radiusLg
                color: Theme.colors.accentSubtle

                NexusSymbol {
                    anchors.centerIn: parent
                    name: root.summary.chassis === "laptop" || root.summary.chassis === "notebook" || root.monitor.batteryLevel >= 0 ? "computer-laptop-symbolic" : "computer-symbolic"
                    size: 32
                    color: Theme.colors.accent
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceXs

                NexusLabel {
                    Layout.fillWidth: true
                    objectName: "computerName"
                    role: NexusLabel.Role.Title
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                    text: computer.name
                }

                NexusLabel {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: computer.model
                }

                NexusLabel {
                    Layout.fillWidth: true
                    objectName: "systemLine"
                    role: NexusLabel.Role.Secondary
                    text: root.monitor.uptime > 0 ? qsTr("%1 · running for %2").arg(computer.system).arg(Format.duration(root.monitor.uptime)) : computer.system
                }
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "attentionCard"

        CardHeader {
            symbol: root.warnings.length > 0 ? "flag-symbolic" : "checkmark-symbolic"
            text: root.warnings.length > 0 ? qsTr("Needs attention") : qsTr("No problems found")
        }

        Repeater {
            // The list is made again with every new value. The rows stay, so a
            // button keeps the focus.
            model: root.warnings.length

            RowLayout {
                id: warning

                required property int index
                readonly property var modelData: root.warnings[index] ?? {
                    symbol: "",
                    text: "",
                    detail: "",
                    serious: false,
                    label: "",
                    action: ""
                }

                Layout.fillWidth: true
                spacing: Theme.spaceSm + Theme.spaceXs

                NexusSymbol {
                    Layout.alignment: Qt.AlignTop
                    name: warning.modelData.symbol
                    size: 22
                    color: warning.modelData.serious ? Theme.colors.danger : Theme.colors.textPrimary
                }

                SettingRow {
                    Layout.fillWidth: true
                    text: warning.modelData.text
                    description: warning.modelData.detail

                    NexusButton {
                        text: warning.modelData.label
                        onClicked: root.follow(warning.modelData.action)
                    }
                }
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            objectName: "unchecked"
            visible: root.unchecked.length > 0
            role: NexusLabel.Role.Secondary
            text: qsTr("Not checked, because the service does not answer: %1.").arg(root.unchecked.join(", "))
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root.narrow ? 1 : 2
        columnSpacing: Theme.spaceLg
        rowSpacing: Theme.spaceLg
        uniformCellWidths: true

        MeterTile {
            symbol: "office-chart-line-symbolic"
            label: qsTr("Processor")
            value: Format.percent(root.monitor.processor)
            detail: root.summary.cpuModel || qsTr("%1 cores").arg(root.monitor.coreCount)
            share: root.monitor.processor
        }

        MeterTile {
            symbol: "dialog-memory-symbolic"
            label: qsTr("Memory")
            value: Format.memory(root.monitor.memoryUsed)
            detail: qsTr("used of %1").arg(Format.memory(root.monitor.memoryTotal))
            share: root.monitor.memoryTotal > 0 ? root.monitor.memoryUsed / root.monitor.memoryTotal : 0
            critical: share > 0.9
        }

        MeterTile {
            visible: root.mainDisk !== null
            symbol: "drive-harddisk-symbolic"
            label: qsTr("System disk")
            value: Format.size(root.mainDisk?.available ?? 0)
            detail: qsTr("free of %1").arg(Format.size(root.mainDisk?.total ?? 0))
            share: root.mainDisk ? 1 - root.mainDisk.available / root.mainDisk.total : 0
            critical: root.mainDisk !== null && root.isNearlyFull(root.mainDisk)
        }

        MeterTile {
            readonly property list<real> received: root.monitor.receivedHistory
            readonly property list<real> sent: root.monitor.sentHistory

            symbol: "network-connect-symbolic"
            label: qsTr("Network")
            value: Format.rate(received.length > 0 ? received[received.length - 1] : 0)
            detail: qsTr("receiving, %1 sending").arg(Format.rate(sent.length > 0 ? sent[sent.length - 1] : 0))
        }

        MeterTile {
            objectName: "batteryTile"
            visible: root.monitor.batteryLevel >= 0
            symbol: "battery-080-symbolic"
            label: qsTr("Battery")
            value: Format.percent(root.monitor.batteryLevel / 100)
            detail: root.batteryText(root.monitor.batteryState)
            share: root.monitor.batteryLevel / 100
            critical: root.monitor.batteryLevel <= 10 && root.monitor.batteryState === "Discharging"
        }

        NexusCard {
            Layout.fillWidth: true
            Layout.fillHeight: true

            CardHeader {
                symbol: "system-software-update-symbolic"
                text: qsTr("Updates")
            }

            NexusLabel {
                Layout.fillWidth: true
                objectName: "updateText"
                text: !root.updatesKnown ? qsTr("The update service does not answer.") : root.updateList.length === 0 ? qsTr("Everything is up to date.") : root.updateList.length === 1 ? qsTr("1 update is waiting.") : qsTr("%1 updates are waiting.").arg(root.updateList.length)
            }

            Item {
                Layout.fillHeight: true
            }

            NexusButton {
                objectName: "openUpdateCenter"
                kind: root.updatesKnown && root.updateList.length > 0 ? NexusButton.Kind.Primary : NexusButton.Kind.Normal
                text: qsTr("Open Update Center")
                onClicked: root.openUpdateCenter()
            }
        }
    }
}
