pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

NexusPage {
    id: root

    required property Backend backend
    required property SystemStatus systemStatus

    readonly property SystemUpdates updates: backend.system
    property real now: Date.now() / 1000
    property string recoveryError

    readonly property string offlineFailure: {
        const status = systemStatus;
        if (status.offlineTime === 0 || status.offlineSucceeded || status.offlineTime <= backend.options.seenFailure)
            return "";
        const text = qsTr("The installation during the restart on %1 failed. The updates are still listed here, so you can try again.").arg(Phrases.moment(status.offlineTime));
        return status.offlineError.length > 0 ? qsTr("%1 Details: %2").arg(text).arg(status.offlineError) : text;
    }

    title: qsTr("Updates")

    Timer {
        interval: 20000
        repeat: true
        running: root.visible
        triggeredOnStart: true
        onTriggered: root.now = Date.now() / 1000
    }

    Connections {
        target: root.updates

        // A check just now must not count as a minute old.
        function onChanged(): void {
            if (root.updates.lastChecked > root.now)
                root.now = Date.now() / 1000;
        }
    }

    MessageBanner {
        objectName: "offlineFailure"
        Layout.fillWidth: true
        error: true
        text: root.offlineFailure
        onDismissed: root.backend.options.seenFailure = root.systemStatus.offlineTime
    }

    MessageBanner {
        objectName: "restorePending"
        Layout.fillWidth: true
        dismissible: false
        text: root.updates.restorePending ? qsTr("The next restart goes back to a snapshot. Updates can be installed after that.") : ""

        NexusButton {
            objectName: "restartToRestore"
            visible: root.backend.canRestart && !root.updates.busy
            text: qsTr("Restart now…")
            onClicked: restartDialog.show()
        }
    }

    MessageBanner {
        objectName: "bootedSnapshot"
        Layout.fillWidth: true
        dismissible: false
        text: {
            if (root.updates.bootedSnapshot.length === 0 || root.updates.restorePending)
                return "";
            const time = root.updates.bootedSnapshotTime;
            const state = time > 0 ? qsTr("You started an older state of the system, from %1.").arg(Phrases.moment(time)) : qsTr("You started an older state of the system.");
            return qsTr("%1 It lasts until the next restart, and updates can't be installed in it. If this state works better, you can keep it.").arg(state);
        }

        NexusButton {
            objectName: "restoreBooted"
            enabled: !root.backend.restoring
            text: root.backend.restoring ? qsTr("Restoring…") : qsTr("Restore this state…")
            onClicked: restoreDialog.show()
        }
    }

    MessageBanner {
        objectName: "restartPending"
        Layout.fillWidth: true
        dismissible: false
        text: root.updates.rebootRequired && !root.updates.installBlocked && root.updates.phase === SystemUpdates.Available ? qsTr("Earlier updates take effect after a restart.") : ""

        NexusButton {
            visible: root.backend.canRestart
            text: qsTr("Restart now…")
            onClicked: restartDialog.show()
        }
    }

    MessageBanner {
        objectName: "problem"
        Layout.fillWidth: true
        error: true
        text: {
            if (root.backend.restartError.length > 0)
                return root.backend.restartError;
            if (root.backend.restoreError.length > 0)
                return root.backend.restoreError;
            if (root.recoveryError.length > 0)
                return root.recoveryError;
            switch (root.updates.problem || root.backend.apps.problem) {
            case "cancel-job":
                return qsTr("This step can't be stopped right now, so it goes on.");
            case "cancel-offline":
                return qsTr("The planned installation could not be cancelled. It still happens during the next restart. Try again.");
            default:
                return "";
            }
        }
        onDismissed: {
            root.backend.restartError = "";
            root.backend.restoreError = "";
            root.recoveryError = "";
            root.dismissNotes();
        }
    }

    MessageBanner {
        objectName: "cancelled"
        Layout.fillWidth: true
        text: {
            if (root.updates.busy)
                return "";
            switch (root.updates.cancelledAction) {
            case "":
                return root.backend.apps.cancelledAction === "update" ? qsTr("Updating the applications was stopped.") : "";
            case "check":
                return qsTr("The check was stopped.");
            case "prepare":
                return qsTr("The download was stopped. Nothing was installed.");
            default:
                return qsTr("The installation was stopped. Updates that are still listed were not installed.");
            }
        }
        onDismissed: root.dismissNotes()
    }

    StatusCard {
        objectName: "statusCard"
        Layout.fillWidth: true
        updates: root.updates
        canRestart: root.backend.canRestart
        now: root.now
        onInstallRequested: installDialog.show()
        onRestartRequested: restartDialog.show()
    }

    NexusCard {
        objectName: "packages"
        Layout.fillWidth: true
        visible: root.updates.available && root.updates.groups.length > 0

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Heading
            text: qsTr("System packages")
        }

        ColumnLayout {
            Layout.fillWidth: true
            // The rows have their own padding, for the hover colour.
            Layout.leftMargin: -12
            Layout.rightMargin: -12
            spacing: Theme.spaceXs

            Repeater {
                model: root.updates.groups

                PackageGroup {
                    required property var modelData

                    Layout.fillWidth: true
                    kind: modelData.kind
                    packages: modelData.packages
                }
            }
        }
    }

    AppsCard {
        objectName: "appsCard"
        Layout.fillWidth: true
        apps: root.backend.apps
    }

    RecoveryCard {
        objectName: "recoveryCard"
        Layout.fillWidth: true
        updates: root.updates
        unsupportedReason: root.backend.unsupportedReason
        canOpenRecovery: root.systemStatus.canOpenRecovery
        now: root.now
        onOpenRequested: root.recoveryError = root.systemStatus.openRecovery() ? "" : qsTr("The Control Center could not be started.")
    }

    NexusDialog {
        id: installDialog

        objectName: "installDialog"
        title: qsTr("Install now?")
        text: qsTr("The updates are installed while you keep working. Save your work first: programs that are open can behave oddly until you start them again, and some updates still need a restart afterwards.")
        confirmText: qsTr("Install now")
        onAccepted: root.updates.installNow()
    }

    NexusDialog {
        id: restartDialog

        objectName: "restartDialog"
        title: qsTr("Restart now?")
        text: {
            const parts = [qsTr("Save your work first. All programs close.")];
            if (root.updates.restorePending)
                parts.push(qsTr("Then the system starts in the state of the snapshot."));
            else if (root.updates.phase === SystemUpdates.Prepared)
                parts.push(qsTr("The updates are installed before the computer starts again. Do not turn it off meanwhile."));
            if (root.backend.apps.busy)
                parts.push(qsTr("The work on your applications is not finished and stops."));
            return parts.join(" ");
        }
        confirmText: qsTr("Restart")
        onAccepted: root.backend.restart()
    }

    NexusDialog {
        id: restoreDialog

        objectName: "restoreDialog"
        title: qsTr("Restore this state?")
        text: qsTr("From the next restart on, the computer uses the system as it is in this snapshot. Programs, updates and system settings that came later are gone. Your personal files stay as they are, and the system that you replace is kept as another snapshot.")
        confirmText: qsTr("Restore")
        onAccepted: root.backend.keepBootedSnapshot()
    }

    // The question was asked for a state that is over. A restart now would stop
    // an installation in the middle.
    readonly property bool working: updates.busy
    onWorkingChanged: {
        if (working) {
            installDialog.close();
            restartDialog.close();
        }
    }

    function dismissNotes(): void {
        if (updates.phase !== SystemUpdates.Failed)
            updates.dismiss();
        if (backend.apps.phase !== AppUpdates.Failed)
            backend.apps.dismiss();
    }
}
