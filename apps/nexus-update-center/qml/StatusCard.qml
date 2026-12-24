import QtQuick
import QtQuick.Layouts
import Nexus.UI

// The state of the system updates in one sentence, and what can be done now.
SmoothCard {
    id: root

    required property SystemUpdates updates
    required property bool canRestart
    // Unix time in seconds, for "5 minutes ago".
    required property real now

    readonly property int phase: updates.phase
    readonly property bool working: [SystemUpdates.Connecting, SystemUpdates.Checking, SystemUpdates.Snapshot, SystemUpdates.Starting, SystemUpdates.Downloading, SystemUpdates.Installing, SystemUpdates.Working].includes(phase)
    readonly property string checkedText: updates.lastChecked > 0 ? qsTr("Last checked %1.").arg(Phrases.ago(updates.lastChecked, now)) : ""
    readonly property string background: qsTr("You can close this window. The work goes on in the background.")

    signal installRequested
    signal restartRequested

    readonly property var words: {
        switch (phase) {
        case SystemUpdates.Connecting:
            return say(qsTr("Connecting"), qsTr("Asking the update service for the current state."), "system-software-update-symbolic");
        case SystemUpdates.Unavailable:
            if (updates.busy)
                return say(qsTr("The update service stopped"), qsTr("It stopped while it was working. Do not turn the computer off for a few minutes, because an installation can still be running. This page continues when the service is back."), "mail-mark-important-symbolic");
            if (updates.ready)
                return say(qsTr("Updates are not available"), qsTr("The system's package service (PackageKit) does not answer. Restart the computer. If this stays, PackageKit may not be installed."), "mail-mark-important-symbolic");
            return say(qsTr("Updates are not available"), qsTr("The NEXUS update service is not running, so this program can't check or install anything. Restart the computer. If this stays, the NEXUS services may not be installed."), "mail-mark-important-symbolic");
        case SystemUpdates.NotChecked:
            return say(qsTr("Not checked yet"), qsTr("This computer has not looked for updates yet."), "system-software-update-symbolic");
        case SystemUpdates.Checking:
            return say(qsTr("Checking for updates"), qsTr("Reading the newest package lists. This takes a moment."), "view-refresh-symbolic");
        case SystemUpdates.UpToDate:
            return say(qsTr("Your system is up to date"), checkedText, "checkmark-symbolic");
        case SystemUpdates.Available:
            return say(Phrases.count(updates.count, qsTr("1 update available"), qsTr("%1 updates available")), [securityText(), checkedText].filter(text => text.length > 0).join(" "), "download-symbolic");
        case SystemUpdates.Snapshot:
            return say(qsTr("Creating a snapshot"), qsTr("It keeps the system as it is now, so you can go back. Keep this window open until the updates start."), "backup-symbolic");
        case SystemUpdates.Starting:
            return say(qsTr("Getting ready"), qsTr("You may be asked for your password."), "system-software-update-symbolic");
        case SystemUpdates.Downloading:
            return say(qsTr("Downloading updates"), qsTr("They will be installed when you restart. %1").arg(background), "download-symbolic");
        case SystemUpdates.Installing:
            return say(qsTr("Installing updates"), qsTr("Do not turn the computer off. %1").arg(background), "install-symbolic");
        case SystemUpdates.Working:
            return say(qsTr("Another task is running"), qsTr("The system's package service is busy with work that another program started."), "package-symbolic");
        case SystemUpdates.Prepared:
            return say(qsTr("Ready to install"), qsTr("The updates are downloaded and will be installed during the next restart. It takes a few minutes longer than usual."), "system-reboot-update-symbolic");
        case SystemUpdates.RestartRequired:
            return say(qsTr("Restart to finish"), qsTr("Updates are installed. Some of them take effect after a restart."), "system-reboot-symbolic");
        default:
            return say(failureTitle(), failureText(), "mail-mark-important-symbolic");
        }
    }

    function say(title: string, text: string, symbol: string): var {
        return {
            "title": title,
            "text": text,
            "symbol": symbol
        };
    }

    function securityText(): string {
        const number = updates.securityCount;
        if (number === 0)
            return "";
        if (number === updates.count)
            return number === 1 ? qsTr("It is a security update.") : qsTr("All of them are security updates.");
        return Phrases.count(number, qsTr("One of them is a security update."), qsTr("%1 of them are security updates."));
    }

    function failureTitle(): string {
        switch (updates.failedAction) {
        case "check":
            return qsTr("The check did not work");
        case "snapshot":
            return qsTr("The snapshot was not created");
        case "prepare":
            return qsTr("The download did not work");
        default:
            return qsTr("The installation did not finish");
        }
    }

    function failureText(): string {
        const advice = Phrases.advice(updates.failureName);
        if (updates.failedAction === "snapshot")
            return qsTr("Nothing was installed. %1").arg(updates.failureName === "NotAuthorized" ? qsTr("Creating a snapshot needs your permission.") : qsTr("There may be too little free space. You can try again, or install without a way back."));
        if (advice.length > 0)
            return advice;
        switch (updates.failedAction) {
        case "check":
            return qsTr("Check your internet connection, then try again.");
        case "prepare":
            return qsTr("Nothing was installed. Check your internet connection and the free disk space, then try again.");
        default:
            return qsTr("Some updates may be installed and others not. Try again. If the system no longer works as it should, go back to a snapshot in Recovery.");
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceMd + Theme.spaceXs

        StatusBadge {
            Layout.alignment: Qt.AlignTop
            symbol: root.words.symbol
            busy: root.working
            danger: root.phase === SystemUpdates.Failed
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: 64
            spacing: Theme.spaceXs

            Item {
                Layout.fillHeight: true
            }

            FadingLabel {
                objectName: "statusTitle"
                Layout.fillWidth: true
                role: NexusLabel.Role.Heading
                font.pixelSize: 22
                text: root.words.title
            }

            FadingLabel {
                objectName: "statusText"
                Layout.fillWidth: true
                visible: text.length > 0
                role: NexusLabel.Role.Secondary
                text: root.words.text
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.working && root.updates.busy && (root.updates.fraction >= 0 || stageLabel.text.length > 0)
        spacing: Theme.spaceSm

        NexusProgressBar {
            objectName: "progress"
            Layout.fillWidth: true
            visible: root.updates.fraction >= 0
            accessibleName: root.words.title
            value: Math.max(0, root.updates.fraction)
        }

        RowLayout {
            Layout.fillWidth: true

            NexusLabel {
                id: stageLabel

                objectName: "stage"
                Layout.fillWidth: true
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                text: Phrases.stage(root.updates.stage)
            }

            NexusLabel {
                visible: root.updates.fraction >= 0
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                font.features: ({
                        "tnum": 1
                    })
                text: qsTr("%1 %").arg(Math.floor(root.updates.fraction * 100))
            }
        }
    }

    NexusLabel {
        objectName: "failureDetails"
        Layout.fillWidth: true
        visible: root.phase === SystemUpdates.Failed && text.length > 0
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
        maximumLineCount: 5
        elide: Text.ElideRight
        text: root.updates.failureMessage.length > 0 ? qsTr("Details: %1").arg(root.updates.failureMessage) : ""
    }

    Flow {
        Layout.fillWidth: true
        visible: [checkButton, prepareButton, installButton, restartButton, undoButton, retryButton, withoutButton, dismissButton, cancelButton].some(button => button.shown)
        spacing: Theme.spaceSm

        StatusAction {
            id: prepareButton

            objectName: "prepare"
            shown: root.phase === SystemUpdates.Available
            kind: NexusButton.Kind.Primary
            text: qsTr("Install at next restart")
            onClicked: root.updates.prepareOffline()
        }

        StatusAction {
            id: installButton

            objectName: "installNow"
            shown: root.phase === SystemUpdates.Available
            text: qsTr("Install now…")
            onClicked: root.installRequested()
        }

        StatusAction {
            id: restartButton

            objectName: "restart"
            shown: root.canRestart && (root.phase === SystemUpdates.Prepared || root.phase === SystemUpdates.RestartRequired)
            kind: NexusButton.Kind.Primary
            symbol: "system-reboot-symbolic"
            text: qsTr("Restart now…")
            onClicked: root.restartRequested()
        }

        StatusAction {
            id: undoButton

            objectName: "cancelOffline"
            shown: root.phase === SystemUpdates.Prepared
            text: qsTr("Don't install")
            onClicked: root.updates.cancelOffline()
        }

        StatusAction {
            id: retryButton

            objectName: "retry"
            shown: root.phase === SystemUpdates.Failed
            kind: NexusButton.Kind.Primary
            text: qsTr("Try again")
            onClicked: root.updates.retry()
        }

        StatusAction {
            id: withoutButton

            objectName: "withoutSnapshot"
            shown: root.phase === SystemUpdates.Failed && root.updates.failedAction === "snapshot"
            text: qsTr("Install without snapshot")
            onClicked: root.updates.continueWithoutSnapshot()
        }

        StatusAction {
            id: dismissButton

            objectName: "dismissFailure"
            shown: root.phase === SystemUpdates.Failed
            text: qsTr("Dismiss")
            onClicked: root.updates.dismiss()
        }

        StatusAction {
            id: checkButton

            objectName: "check"
            shown: [SystemUpdates.UpToDate, SystemUpdates.NotChecked, SystemUpdates.Available, SystemUpdates.RestartRequired].includes(root.phase)
            kind: root.phase === SystemUpdates.NotChecked ? NexusButton.Kind.Primary : NexusButton.Kind.Normal
            symbol: "view-refresh-symbolic"
            text: root.updates.lastChecked > 0 ? qsTr("Check again") : qsTr("Check for updates")
            onClicked: root.updates.check()
        }

        StatusAction {
            id: cancelButton

            objectName: "cancel"
            shown: root.updates.cancellable && root.phase !== SystemUpdates.Working
            enabled: !root.updates.cancelling
            text: root.updates.cancelling ? qsTr("Stopping…") : qsTr("Cancel")
            onClicked: root.updates.cancelJob()
        }
    }

    NexusLabel {
        Layout.fillWidth: true
        visible: root.phase === SystemUpdates.Available
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
        text: qsTr("Installing during a restart is recommended: the updates are downloaded now, and no program uses the files while they are replaced.")
    }
}
