pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.System
import Nexus.UI

// Snapshots of the system: make one, go back to one, delete one.
NexusPage {
    id: root

    required property NexusService recovery

    readonly property bool supported: recovery.ready && recovery.values.Supported === true
    readonly property var snapshots: supported ? recovery.values.Snapshots ?? [] : []
    readonly property string pending: recovery.values.PendingRestore ?? ""
    readonly property var pendingSnapshot: snapshots.find(snapshot => snapshot.id === pending) ?? null
    // The snapshot that was started from the boot menu, or empty. Older services
    // do not have the property.
    readonly property string booted: recovery.ready ? recovery.values.BootedSnapshot ?? "" : ""
    readonly property var bootedSnapshot: snapshots.find(snapshot => snapshot.id === booted) ?? null
    // What is running, or empty.
    property string work
    // The snapshot a question is about.
    property var target: ({})
    property string message
    property bool messageIsError: false

    function report(text: string, isError: bool): void {
        message = text;
        messageIsError = isError;
    }

    function run(method: string, args: list<var>, activity: string, success: string, failure: string): void {
        if (work !== "")
            return;
        work = activity;
        message = "";
        recovery.call(method, args, (error, result) => {
            root.work = "";
            if (!error)
                root.report(success, false);
            else if (error.name === "NotAuthorized" || error.name === "Cancelled")
                root.report(qsTr("Nothing was changed, because permission was not given."), false);
            else
                root.report(Format.problem(failure, error.name, error.message), true);
        });
    }

    function askToRestore(snapshot: var): void {
        target = snapshot;
        restoreDialog.show();
    }

    function nameOf(snapshot: var): string {
        return snapshot.description || kindOf(snapshot.kind);
    }

    function kindOf(kind: string): string {
        switch (kind) {
        case "manual":
            return qsTr("Made by you");
        case "update":
            return qsTr("Before an update");
        case "before-restore":
            return qsTr("Before going back");
        default:
            return qsTr("Snapshot");
        }
    }

    title: qsTr("Recovery")

    // An old result would only confuse on the next visit.
    onVisibleChanged: {
        if (!visible)
            message = "";
    }

    MessageBanner {
        Layout.fillWidth: true
        objectName: "recoveryMessage"
        text: root.message
        error: root.messageIsError
        onDismissed: root.message = ""
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "recoveryMissing"
        visible: !root.supported

        EmptyState {
            Layout.fillWidth: true
            objectName: "recoveryReason"
            symbol: "backup-symbolic"
            title: root.recovery.ready ? qsTr("Snapshots do not work on this computer") : qsTr("The recovery service is not available")
            text: root.recovery.ready ? root.recovery.values.UnsupportedReason || qsTr("The service gives no reason.") : qsTr("Snapshots cannot be shown until it runs again. This page updates by itself.")
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "bootedCard"
        visible: root.supported && root.booted !== ""

        CardHeader {
            symbol: "backup-symbolic"
            text: qsTr("This is a snapshot")
        }

        NexusLabel {
            Layout.fillWidth: true
            objectName: "bootedText"
            text: (root.bootedSnapshot ? qsTr("The computer was started from “%1” from %2.").arg(root.nameOf(root.bootedSnapshot)).arg(Format.date(root.bootedSnapshot.created)) : qsTr("The computer was started from a snapshot.")) + " " + (root.pending === "" ? qsTr("Changes to the system are lost at the next restart. Your personal files are kept. To keep the system like this, go back to the snapshot.") : qsTr("Changes to the system are lost at the next restart. Your personal files are kept."))
        }

        NexusButton {
            objectName: "restoreBooted"
            visible: root.bootedSnapshot !== null && root.pending === ""
            enabled: root.work === ""
            kind: NexusButton.Kind.Primary
            text: qsTr("Go back to this snapshot")
            onClicked: root.askToRestore(root.bootedSnapshot)
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "pendingCard"
        visible: root.supported && root.pending !== ""

        CardHeader {
            symbol: "system-reboot-symbolic"
            text: qsTr("Restart to go back")
        }

        NexusLabel {
            Layout.fillWidth: true
            text: root.pendingSnapshot ? qsTr("At the next restart, the system goes back to “%1” from %2. Save your work, then restart from the power menu. Until then, no other snapshot can be made or chosen.").arg(root.nameOf(root.pendingSnapshot)).arg(Format.date(root.pendingSnapshot.created)) : qsTr("At the next restart, the system goes back to a snapshot. Save your work, then restart from the power menu. Until then, no other snapshot can be made or chosen.")
        }

        NexusButton {
            objectName: "cancelRestore"
            enabled: root.work === ""
            text: qsTr("Do not go back")
            onClicked: root.run("CancelRestore", [], qsTr("Cancelling…"), qsTr("The system stays as it is."), qsTr("Going back could not be cancelled."))
        }
    }

    NexusCard {
        Layout.fillWidth: true
        visible: root.supported

        CardHeader {
            symbol: "backup-symbolic"
            text: qsTr("Snapshots")

            NexusButton {
                objectName: "createSnapshot"
                // The service refuses it in both cases, because it would be lost.
                enabled: root.work === "" && root.pending === "" && root.booted === ""
                kind: root.booted === "" ? NexusButton.Kind.Primary : NexusButton.Kind.Normal
                text: qsTr("New snapshot")
                onClicked: {
                    description.clear();
                    createDialog.show();
                }
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            text: qsTr("A snapshot keeps the system as it is now: apps, updates and system settings. It is not a backup, and it does not contain your personal files.")
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: root.work !== ""
            text: root.work
        }

        NexusProgressBar {
            Layout.fillWidth: true
            visible: root.work !== ""
            indeterminate: true
            accessibleName: root.work
        }

        EmptyState {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceSm
            visible: root.snapshots.length === 0
            title: qsTr("No snapshots yet")
            text: qsTr("Make one before you change something important.")
        }

        Repeater {
            model: root.snapshots

            NexusListItem {
                id: row

                required property var modelData
                readonly property bool isPending: modelData.id === root.pending
                readonly property bool isBooted: modelData.id === root.booted

                Layout.fillWidth: true
                flat: true
                symbol: modelData.kind === "update" ? "system-software-update-symbolic" : modelData.kind === "before-restore" ? "document-revert-symbolic" : "backup-symbolic"
                text: root.nameOf(modelData)
                subtitle: [Format.date(modelData.created), modelData.description ? root.kindOf(modelData.kind) : "", isBooted ? qsTr("in use now") : "", isPending ? qsTr("used at the next restart") : ""].filter(part => part.length > 0).join(" · ")

                NexusIconButton {
                    objectName: "restore-" + row.modelData.id
                    // Only one can wait for the restart.
                    enabled: root.work === "" && root.pending === ""
                    symbol: "document-revert-symbolic"
                    text: qsTr("Go back to %1").arg(root.nameOf(row.modelData))
                    onClicked: root.askToRestore(row.modelData)
                }

                NexusIconButton {
                    objectName: "delete-" + row.modelData.id
                    enabled: root.work === "" && !row.isPending && !row.isBooted
                    symbol: "edit-delete-symbolic"
                    text: qsTr("Delete %1").arg(root.nameOf(row.modelData))
                    onClicked: {
                        root.target = row.modelData;
                        deleteDialog.show();
                    }
                }
            }
        }
    }

    NexusDialog {
        id: createDialog

        objectName: "createDialog"
        title: qsTr("New snapshot")
        text: qsTr("A short note helps you to find it later.")
        confirmText: qsTr("Create")
        confirmEnabled: description.text.trim().length > 0
        onAccepted: root.run("CreateSnapshot", [description.text.trim()], qsTr("Making a snapshot…"), qsTr("The snapshot is ready."), qsTr("The snapshot could not be made."))

        NexusTextField {
            id: description

            objectName: "snapshotDescription"
            Layout.fillWidth: true
            maximumLength: 120
            placeholderText: qsTr("For example: before the new graphics driver")
            onAccepted: createDialog.accept()
        }
    }

    NexusDialog {
        id: restoreDialog

        objectName: "restoreDialog"
        title: qsTr("Go back to this snapshot?")
        text: qsTr("“%1”, %2\n\nThe system goes back at the next restart. Apps, updates and system settings from after that time are gone then. Your files in the home folder stay as they are. The installed system is kept as a snapshot, so you can return to it.").arg(root.nameOf(root.target)).arg(Format.date(root.target.created ?? 0))
        confirmText: qsTr("Go back")
        destructive: true
        onAccepted: root.run("RestoreSnapshot", [root.target.id], qsTr("Preparing…"), qsTr("Ready. Restart the computer to go back."), qsTr("The snapshot cannot be used."))
    }

    NexusDialog {
        id: deleteDialog

        objectName: "deleteDialog"
        title: qsTr("Delete this snapshot?")
        text: qsTr("“%1”, %2\n\nYou cannot go back to it any more. This cannot be undone.").arg(root.nameOf(root.target)).arg(Format.date(root.target.created ?? 0))
        confirmText: qsTr("Delete")
        destructive: true
        onAccepted: root.run("DeleteSnapshot", [root.target.id], qsTr("Deleting…"), qsTr("The snapshot is deleted."), qsTr("The snapshot could not be deleted."))
    }
}
