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
        text: root.updates.restorePending ? qsTr("The next restart goes back to a snapshot. Updates that you install before that will be gone. Restart first, then update.") : ""
    }

    MessageBanner {
        objectName: "restartPending"
        Layout.fillWidth: true
        dismissible: false
        text: root.updates.rebootRequired && root.updates.phase === SystemUpdates.Available ? qsTr("Earlier updates take effect after a restart.") : ""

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
            if (root.recoveryError.length > 0)
                return root.recoveryError;
            switch (root.updates.problem || root.backend.apps.problem) {
            case "cancel-job":
                return qsTr("This step can't be stopped any more. It goes on until it is done.");
            case "cancel-offline":
                return qsTr("The planned installation could not be cancelled. It still happens during the next restart. Try again.");
            default:
                return "";
            }
        }
        onDismissed: {
            root.backend.restartError = "";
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
        options: root.backend.options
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
        text: root.updates.phase === SystemUpdates.Prepared ? qsTr("Save your work first. All programs close, and the updates are installed before the computer starts again. Do not turn it off meanwhile.") : qsTr("Save your work first. All programs close.")
        confirmText: qsTr("Restart")
        onAccepted: root.backend.restart()
    }

    function dismissNotes(): void {
        if (updates.phase !== SystemUpdates.Failed)
            updates.dismiss();
        if (backend.apps.phase !== AppUpdates.Failed)
            backend.apps.dismiss();
    }
}
