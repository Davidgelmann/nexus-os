import QtQuick
import Nexus.UI
import Nexus.AppKit

SidebarWindow {
    id: root

    // Files of the system that are only read. Tests use their own.
    property string logDirectory: "/var/log/apt"
    property string offlineResultFile: "/var/lib/PackageKit/offline-update-competed" // Spelled like this in PackageKit.

    readonly property bool creatingSnapshot: backend.system.phase === SystemUpdates.Snapshot
    property bool leaving: false

    title: qsTr("Update Center")
    heading: qsTr("Update Center")
    pages: [
        {
            id: "updates",
            label: qsTr("Updates"),
            symbol: "system-software-update-symbolic"
        },
        {
            id: "history",
            label: qsTr("History"),
            symbol: "view-history-symbolic"
        },
        {
            id: "options",
            label: qsTr("Options"),
            symbol: "configure-symbolic"
        }
    ]

    // A running job belongs to the service and goes on without this window. Only
    // the step from the snapshot to the installation is done here.
    onClosing: close => {
        if (creatingSnapshot && !leaving) {
            close.accepted = false;
            leaveDialog.show();
        }
    }
    onCreatingSnapshotChanged: {
        if (!creatingSnapshot)
            leaveDialog.close();
    }
    onCurrentPageChanged: {
        if (currentPage === "history")
            history.reload();
        else if (currentPage === "options")
            status.refresh();
    }

    readonly property Backend backend: Backend {
        id: backend
    }
    readonly property HistoryModel history: HistoryModel {
        id: history

        directory: root.logDirectory
    }
    readonly property SystemStatus systemStatus: SystemStatus {
        id: status

        offlineResultFile: root.offlineResultFile
    }

    readonly property Connections installed: Connections {
        target: backend.system

        function onJobSucceeded(kind: string): void {
            if (kind === "install")
                history.reload();
        }
    }

    UpdatesPage {
        objectName: "updatesPage"
        backend: root.backend
        systemStatus: root.systemStatus

        NexusDialog {
            id: leaveDialog

            objectName: "leaveDialog"
            title: qsTr("Close before the updates start?")
            text: qsTr("The snapshot is still being created. If you close this window now, the updates will not be installed. Once they have started, you can close it.")
            confirmText: qsTr("Close anyway")
            cancelText: qsTr("Keep open")
            destructive: true
            onAccepted: {
                root.leaving = true;
                root.close();
            }
        }
    }

    HistoryPage {
        objectName: "historyPage"
        history: root.history
    }

    OptionsPage {
        objectName: "optionsPage"
        options: root.backend.options
        systemStatus: root.systemStatus
    }
}
