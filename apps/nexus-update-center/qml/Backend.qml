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
        automaticCheck: root.options.automaticCheck

        onCallRequested: (method, args, token) => root.forward(root.system, root.updatesService, method, args, token)
        // One check covers everything the page shows.
        onCheckStarted: root.apps.refresh()
    }

    readonly property AppUpdates apps: AppUpdates {
        ready: root.flatpakService.ready
        values: root.flatpakService.values

        onCallRequested: (method, args, token) => root.forward(root.apps, root.flatpakService, method, args, token)
    }

    readonly property UpdateOptions options: UpdateOptions {}

    readonly property bool canRestart: powerService.ready && (powerService.values.Actions ?? []).includes("reboot")
    readonly property string unsupportedReason: recoveryService.ready ? recoveryService.values.UnsupportedReason ?? "" : ""
    property string restartError
    // The service was asked and may be waiting for the user's password.
    property bool restoring: false
    property string restoreError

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

    function forward(state: var, service: NexusService, method: string, args: var, token: int): void {
        service.call(method, args, (error, result) => state.reply(token, result, error ? error.name : "", error ? error.message : ""));
    }

    // Makes the snapshot that runs now the system that starts from now on.
    function keepBootedSnapshot(): void {
        const id = system.bootedSnapshot;
        if (restoring || id.length === 0)
            return;
        restoring = true;
        restoreError = "";
        recoveryService.call("RestoreSnapshot", [id], error => {
            root.restoring = false;
            if (error)
                root.restoreError = root.restoreAdvice(error.name, error.message);
        });
    }

    function restoreAdvice(name: string, message: string): string {
        switch (name) {
        case "NotAuthorized":
            return qsTr("Permission was not given, so nothing was restored.");
        case "Busy":
            return qsTr("Another restore already waits for the restart.");
        case "NotFound":
            return qsTr("This snapshot no longer exists, so it can't be restored. Restart to go back to the normal system.");
        default:
            return message.length > 0 ? qsTr("The state could not be restored. Try again. Details: %1").arg(message) : qsTr("The state could not be restored. Try again.");
        }
    }

    function restart(): void {
        restartError = "";
        powerService.call("Perform", ["reboot"], (error, result) => {
            if (error)
                root.restartError = error.name === "NotAuthorized" ? qsTr("Permission to restart was not given.") : qsTr("The computer could not be restarted. Restart it from the power menu.");
        });
    }
}
