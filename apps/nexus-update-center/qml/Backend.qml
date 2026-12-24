import QtQuick
import Nexus.System

// Connects the state objects to the NEXUS services. This is the only place
// that calls a service or listens to one.
QtObject {
    id: root

    readonly property SystemUpdates system: SystemUpdates {
        ready: root.updatesService.ready
        values: root.updatesService.values
        recoveryReady: root.recoveryService.ready
        recoveryValues: root.recoveryService.values
        snapshotFirst: root.options.snapshotFirst
        automaticCheck: root.options.automaticCheck

        onCallRequested: (service, method, args, token) => root.forward(root.system, service, method, args, token)
        // One check covers everything the page shows.
        onCheckStarted: root.apps.refresh()
    }

    readonly property AppUpdates apps: AppUpdates {
        ready: root.flatpakService.ready
        values: root.flatpakService.values

        onCallRequested: (service, method, args, token) => root.forward(root.apps, service, method, args, token)
    }

    readonly property UpdateOptions options: UpdateOptions {}

    readonly property bool canRestart: powerService.ready && (powerService.values.Actions ?? []).includes("reboot")
    readonly property string unsupportedReason: recoveryService.ready ? recoveryService.values.UnsupportedReason ?? "" : ""
    property string restartError

    readonly property NexusService updatesService: NexusService {
        service: "Updates"
        // Not a handler with arguments: Qt 6.10 generates code for it that does
        // not compile.
        Component.onCompleted: notified.connect(root.system.notified)
    }
    readonly property NexusService flatpakService: NexusService {
        service: "Flatpak"
        Component.onCompleted: notified.connect(root.apps.notified)
    }
    readonly property NexusService recoveryService: NexusService {
        service: "Recovery"
    }
    readonly property NexusService powerService: NexusService {
        service: "Power"
    }

    function forward(state: var, service: string, method: string, args: var, token: int): void {
        const target = service === "Recovery" ? recoveryService : service === "Flatpak" ? flatpakService : updatesService;
        target.call(method, args, (error, result) => state.reply(token, result, error ? error.name : "", error ? error.message : ""));
    }

    function restart(): void {
        restartError = "";
        powerService.call("Perform", ["reboot"], (error, result) => {
            if (error)
                root.restartError = error.name === "NotAuthorized" ? qsTr("Permission to restart was not given.") : qsTr("The computer could not be restarted. Restart it from the power menu.");
        });
    }
}
