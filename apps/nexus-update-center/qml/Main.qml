import QtQuick
import Nexus.AppKit

SidebarWindow {
    id: root

    // Files of the system that are only read. Tests use their own.
    property string logDirectory: "/var/log/apt"
    property string offlineResultFile: "/var/lib/PackageKit/offline-update-competed" // Spelled like this in PackageKit.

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
