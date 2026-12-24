import QtQuick
import Nexus.AppKit
import Nexus.System

SidebarWindow {
    id: root

    // Nothing is measured while nobody can see it.
    readonly property bool watched: visible && exposure.exposed
    readonly property ExposureWatch exposure: ExposureWatch {
        window: root
    }

    title: qsTr("Control Center")
    heading: qsTr("Control Center")
    pages: [
        {
            id: "overview",
            label: qsTr("Overview"),
            symbol: "dashboard-show-symbolic"
        },
        {
            id: "performance",
            label: qsTr("Performance"),
            symbol: "office-chart-line-symbolic"
        },
        {
            id: "processes",
            label: qsTr("Processes"),
            symbol: "view-list-details-symbolic"
        },
        {
            id: "storage",
            label: qsTr("Storage"),
            symbol: "drive-harddisk-symbolic"
        },
        {
            id: "hardware",
            label: qsTr("Hardware"),
            symbol: "computer-symbolic"
        },
        {
            id: "gaming",
            label: qsTr("Gaming"),
            symbol: "input-gamepad-symbolic"
        },
        {
            id: "recovery",
            label: qsTr("Recovery"),
            symbol: "backup-symbolic"
        }
    ]

    readonly property SystemMonitor systemMonitor: SystemMonitor {
        active: root.watched
    }

    readonly property StorageMonitor storageMonitor: StorageMonitor {
        active: root.watched
        Component.onCompleted: readDisks()
    }

    readonly property NexusService updateService: NexusService {
        service: "Updates"
    }

    readonly property NexusService hardwareService: NexusService {
        service: "Hardware"
    }

    readonly property NexusService gamingService: NexusService {
        service: "Gaming"
    }

    readonly property NexusService recoveryService: NexusService {
        service: "Recovery"
    }

    OverviewPage {
        objectName: "overviewPage"
        monitor: root.systemMonitor
        storage: root.storageMonitor
        updates: root.updateService
        hardware: root.hardwareService
        recovery: root.recoveryService
        onPageRequested: page => root.showPage(page)
    }

    PerformancePage {
        objectName: "performancePage"
        monitor: root.systemMonitor
    }

    ProcessesPage {
        objectName: "processesPage"
        watched: root.watched
    }

    StoragePage {
        objectName: "storagePage"
        storage: root.storageMonitor
    }

    HardwarePage {
        objectName: "hardwarePage"
        hardware: root.hardwareService
    }

    GamingPage {
        objectName: "gamingPage"
        gaming: root.gamingService
        onPageRequested: page => root.showPage(page)
    }

    RecoveryPage {
        objectName: "recoveryPage"
        recovery: root.recoveryService
    }
}
