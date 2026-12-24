pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.ShellKit
import Nexus.System
import Nexus.UI

// Whether games can run, and what is missing for it.
NexusPage {
    id: root

    required property NexusService gaming
    // Tests set this to see the page as it is on a live medium.
    property bool live: computer.live

    signal pageRequested(string page)

    // False also while the service makes its first check.
    readonly property bool checked: gaming.ready && gaming.values.Available === true
    readonly property var steam: checked ? gaming.values.Steam ?? {} : {}
    readonly property bool steamInstalled: steam.installed === true
    readonly property var graphics: checked ? gaming.values.Graphics ?? [] : []
    readonly property var checks: checked ? gaming.values.Checks ?? [] : []
    readonly property bool canInstall: !live && checks.some(check => check.action === "install")
    // Problems that installing what is missing does not solve.
    readonly property var obstacles: checks.filter(check => check.state === "problem" && check.action !== "install")
    // "unchecked", "blocked", "missing", "unsure" or "ready"
    readonly property string overall: {
        if (!checked || checks.length === 0)
            return "unchecked";
        if (obstacles.length > 0)
            return "blocked";
        if (!steamInstalled || checks.some(check => check.state === "advice" || check.state === "problem"))
            return "missing";
        return checks.some(check => check.state !== "good") ? "unsure" : "ready";
    }

    // The installation on the service, also one that another window started.
    readonly property var serviceJob: (gaming.values.Jobs ?? []).find(entry => entry.kind === "install") ?? null
    readonly property string serviceJobId: serviceJob?.id ?? ""
    // From the question for the list until the job has ended.
    property bool installing: false
    property bool cancelling: false
    // Its end can be known here before the service takes it off its list.
    property string endedJob
    property bool refreshing: false
    property var packages: []
    property string message
    property bool messageIsError: false

    function report(text: string, isError: bool): void {
        message = text;
        messageIsError = isError;
    }

    function refresh(): void {
        if (!gaming.ready || refreshing)
            return;
        refreshing = true;
        gaming.call("Refresh", [], (error, result) => {
            root.refreshing = false;
            if (error)
                root.report(Format.problem(qsTr("The computer could not be checked again."), error.name, error.message), true);
        });
    }

    function askToInstall(): void {
        if (installing)
            return;
        message = "";
        installing = true;
        gaming.call("ListMissing", [], (error, result) => {
            root.installing = false;
            if (error) {
                root.report(Format.problem(qsTr("What is missing could not be listed."), error.name, error.message), true);
            } else if ((result ?? []).length === 0) {
                root.report(qsTr("There is nothing left to install."), false);
                root.refresh();
            } else if (root.visible) {
                root.packages = result;
                installDialog.show();
            }
        });
    }

    function install(): void {
        installing = true;
        gaming.call("Install", [], (error, result) => {
            if (error)
                root.finish(false, error.name, error.message);
            else
                job.jobId = result;
        });
    }

    function cancel(): void {
        cancelling = true;
        gaming.call("CancelJob", [job.jobId], (error, result) => {
            root.cancelling = false;
            // It can have ended in the meantime.
            if (error && error.name !== "NotFound")
                root.report(Format.problem(qsTr("The installation could not be cancelled."), error.name, error.message), true);
        });
    }

    function finish(success: bool, error: string, details: string): void {
        endedJob = job.jobId;
        job.jobId = "";
        installing = false;
        cancelling = false;
        if (success)
            report(qsTr("The installation is finished."), false);
        else if (error === "NotAuthorized")
            // The person changed their mind, which is not a fault.
            report(qsTr("Nothing was installed, because permission was not given."), false);
        else if (error === "Cancelled")
            report(qsTr("The installation was cancelled."), false);
        else
            report(Format.problem(qsTr("The installation did not work."), error, details), true);
    }

    function openSteam(): void {
        message = "";
        if (!AppLauncher.launch(steam.desktopId ?? ""))
            report(qsTr("Steam was not found. Check again."), true);
    }

    function follow(action: string): void {
        message = "";
        switch (action) {
        case "install":
            askToInstall();
            break;
        case "install-driver":
            pageRequested("hardware");
            break;
        case "update":
            if (!AppLauncher.launch("io.github.davidgelmann.NexusUpdateCenter"))
                report(qsTr("The Update Center is not installed."), true);
            break;
        }
    }

    title: qsTr("Gaming")

    onServiceJobIdChanged: {
        if (serviceJobId !== "" && serviceJobId !== endedJob && job.jobId === "" && !installing) {
            installing = true;
            job.jobId = serviceJobId;
        }
    }

    onVisibleChanged: {
        if (visible) {
            // Drivers and Steam can have come from elsewhere since the last look.
            if (checked && !installing)
                refresh();
        } else {
            message = "";
        }
    }

    Connections {
        target: AppLauncher
        enabled: root.visible

        // Installed, but it does not start.
        function onFailed(message: string): void {
            root.report(message, true);
        }
    }

    ComputerInfo {
        id: computer
    }

    NexusJob {
        id: job

        service: root.gaming
        onFinished: (success, error, details) => root.finish(success, error, details)
    }

    MessageBanner {
        Layout.fillWidth: true
        objectName: "gamingMessage"
        text: root.message
        error: root.messageIsError
        onDismissed: root.message = ""
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "gamingMissing"
        visible: !root.gaming.ready

        EmptyState {
            Layout.fillWidth: true
            symbol: "input-gamepad-symbolic"
            title: qsTr("The gaming service is not available")
            text: qsTr("Nothing can be checked or installed until it runs again. This page updates by itself.")
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "gamingState"
        visible: root.gaming.ready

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
                    name: "input-gamepad-symbolic"
                    size: 32
                    color: Theme.colors.accent
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceXs

                NexusLabel {
                    Layout.fillWidth: true
                    objectName: "gamingTitle"
                    role: NexusLabel.Role.Heading
                    text: {
                        switch (root.overall) {
                        case "ready":
                            return qsTr("Ready for games");
                        case "missing":
                            return qsTr("A few things are missing");
                        case "blocked":
                            return qsTr("Not possible yet");
                        case "unsure":
                            return qsTr("Not everything could be checked");
                        default:
                            return qsTr("Not checked yet");
                        }
                    }
                }

                NexusLabel {
                    Layout.fillWidth: true
                    objectName: "gamingText"
                    role: NexusLabel.Role.Secondary
                    text: {
                        switch (root.overall) {
                        case "ready":
                            return qsTr("Steam is installed, and all checks are in order.");
                        case "missing":
                            return root.steamInstalled ? qsTr("Steam is installed. The checks below say what can be better.") : qsTr("Steam is not installed yet. The checks below say what else is missing.");
                        case "blocked":
                            return qsTr("This has to be solved first: %1.").arg(root.obstacles.map(check => GamingChecks.title(check).replace(/\.$/, "")).join(", "));
                        case "unsure":
                            return qsTr("Steam is installed, and no problem was found.");
                        default:
                            return qsTr("The first check takes a few seconds. If this does not change, check again.");
                        }
                    }
                }
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            objectName: "gamingLive"
            visible: root.live
            text: qsTr("You are trying NEXUS OS without installing it. Whatever is added now is gone after a restart, so nothing can be installed here. Install NEXUS OS first.")
        }

        ColumnLayout {
            Layout.fillWidth: true
            objectName: "gamingProgress"
            visible: job.running
            spacing: Theme.spaceSm

            NexusLabel {
                Layout.fillWidth: true
                text: [job.stage || qsTr("Installing…"), job.fraction >= 0 ? Format.percent(job.fraction) : ""].filter(part => part.length > 0).join(" · ")
            }

            NexusProgressBar {
                Layout.fillWidth: true
                indeterminate: job.fraction < 0
                value: Math.max(0, job.fraction)
                accessibleName: qsTr("Installing what is missing")
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: root.canInstall || root.steamInstalled || job.running || root.overall === "unchecked"
            spacing: Theme.spaceSm

            NexusButton {
                objectName: "gamingInstall"
                visible: root.canInstall && !job.running
                enabled: !root.installing
                kind: NexusButton.Kind.Primary
                text: root.steamInstalled ? qsTr("Install what is missing") : qsTr("Install Steam and what is missing")
                onClicked: root.askToInstall()
            }

            NexusButton {
                objectName: "gamingCancel"
                visible: job.running
                enabled: !root.cancelling && root.serviceJobId === job.jobId && root.serviceJob?.cancellable === true
                text: qsTr("Cancel")
                Accessible.name: qsTr("Cancel the installation")
                onClicked: root.cancel()
            }

            NexusButton {
                objectName: "gamingOpenSteam"
                visible: root.steamInstalled && !job.running
                kind: root.canInstall ? NexusButton.Kind.Normal : NexusButton.Kind.Primary
                text: qsTr("Open Steam")
                onClicked: root.openSteam()
            }

            NexusButton {
                objectName: "gamingRecheck"
                visible: root.overall === "unchecked"
                enabled: !root.refreshing
                text: qsTr("Check again")
                onClicked: root.refresh()
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "gamingChecks"
        visible: root.checks.length > 0

        CardHeader {
            symbol: "view-list-details-symbolic"
            text: qsTr("Checks")

            NexusIconButton {
                objectName: "refreshGaming"
                symbol: "view-refresh-symbolic"
                text: qsTr("Check again")
                enabled: !root.refreshing && !root.installing
                onClicked: {
                    root.message = "";
                    root.refresh();
                }
            }
        }

        Repeater {
            // The list is made again with every check. The rows stay, so a
            // button keeps the focus.
            model: root.checks.length

            RowLayout {
                id: row

                required property int index
                readonly property var check: root.checks[index] ?? {
                    id: "",
                    state: "",
                    message: "",
                    action: ""
                }

                Layout.fillWidth: true
                spacing: Theme.spaceSm + Theme.spaceXs

                Accessible.role: Accessible.Grouping
                Accessible.name: [GamingChecks.title(check), GamingChecks.stateName(check.state)].join(": ")

                NexusSymbol {
                    Layout.alignment: Qt.AlignTop
                    name: GamingChecks.symbol(row.check.state)
                    size: 22
                    color: row.check.state === "problem" ? Theme.colors.danger : row.check.state === "unknown" ? Theme.colors.textSecondary : Theme.colors.accent
                }

                SettingRow {
                    Layout.fillWidth: true
                    text: GamingChecks.title(row.check)
                    description: GamingChecks.description(row.check)

                    NexusButton {
                        objectName: "check-" + row.check.id
                        visible: text.length > 0 && !(root.live && row.check.action !== "update")
                        enabled: row.check.action !== "install" || !root.installing
                        text: GamingChecks.actionLabel(row.check.action)
                        Accessible.name: text + ": " + GamingChecks.title(row.check)
                        onClicked: root.follow(row.check.action)
                    }
                }
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "gamingGraphics"
        visible: root.graphics.length > 0

        CardHeader {
            symbol: "video-display-symbolic"
            text: qsTr("Graphics")
        }

        Repeater {
            model: root.graphics

            RowLayout {
                id: card

                required property var modelData

                Layout.fillWidth: true
                spacing: Theme.spaceMd

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    NexusLabel {
                        Layout.fillWidth: true
                        text: [card.modelData.vendor, card.modelData.model].filter(part => part).join(" ") || qsTr("Unknown graphics card")
                    }

                    NexusLabel {
                        Layout.fillWidth: true
                        role: NexusLabel.Role.Secondary
                        font.pixelSize: Theme.fontCaption
                        text: card.modelData.software ? qsTr("Drawn by the processor, not by a graphics card. This is far too slow for most games.") : card.modelData.driver ? qsTr("Driver: %1").arg([card.modelData.driver, card.modelData.driverVersion].filter(part => part).join(" ")) : qsTr("No driver")
                    }
                }

                NexusSymbol {
                    visible: card.modelData.software === true || !card.modelData.vulkan
                    name: "dialog-warning-symbolic"
                    color: Theme.colors.danger
                }

                NexusLabel {
                    Layout.maximumWidth: 144
                    role: NexusLabel.Role.Secondary
                    text: card.modelData.vulkan ? qsTr("Vulkan %1").arg(card.modelData.vulkan) : qsTr("No Vulkan")
                }
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "gamingOptions"
        visible: root.checked

        CardHeader {
            symbol: "configure-symbolic"
            text: qsTr("Launch options")
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            text: qsTr("In Steam, open the properties of a game and paste one of these lines under “Launch options”.")
        }

        CopyField {
            Layout.fillWidth: true
            objectName: "optionsRun"
            label: qsTr("More power while the game runs")
            value: "nexus-game run -- %command%"
        }

        CopyField {
            Layout.fillWidth: true
            objectName: "optionsOverlay"
            label: qsTr("The same, with frame rate and load on the screen")
            value: "nexus-game run --overlay -- %command%"
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "gamingLimits"
        visible: root.checked

        CardHeader {
            symbol: "help-about-symbolic"
            text: qsTr("Will my game run?")
        }

        NexusLabel {
            Layout.fillWidth: true
            text: qsTr("Proton runs many Windows games, but not all. Some online games refuse Linux because of their anti-cheat software. The graphics driver and the hardware matter too. Look a game up before you buy it.")
        }

        Flow {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            NexusButton {
                objectName: "openProtonDb"
                symbol: "globe-symbolic"
                text: qsTr("Reports by players (ProtonDB)")
                onClicked: AppLauncher.openUrl("https://www.protondb.com")
            }

            NexusButton {
                objectName: "openValveList"
                symbol: "globe-symbolic"
                text: qsTr("Tested by Valve (Steam Deck)")
                onClicked: AppLauncher.openUrl("https://www.steamdeck.com/verified")
            }
        }
    }

    NexusDialog {
        id: installDialog

        objectName: "gamingDialog"
        title: qsTr("Install what is missing?")
        text: {
            const list = qsTr("These packages and what they need come from the Ubuntu archive:\n\n%1").arg(root.packages.join(", "));
            return root.packages.some(name => name.startsWith("steam-installer")) ? list + "\n\n" + qsTr("Steam is proprietary software by Valve. It downloads itself from Valve when you open it for the first time, and you need an account.") : list;
        }
        confirmText: qsTr("Install")
        onAccepted: root.install()
    }
}
