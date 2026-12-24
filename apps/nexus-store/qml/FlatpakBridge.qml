import QtQuick
import Nexus.System

// The only place that talks to the NEXUS Flatpak service. FlatpakSource decides
// what to call and this passes it on.
Item {
    id: root

    required property FlatpakSource source

    // Bound one by one: `service.values` stays the same object when a value in
    // it changes.
    readonly property var available: service.values.Available
    readonly property var remotes: service.values.Remotes
    readonly property var installed: service.values.Installed

    function update(): void {
        if (service.ready)
            waiting.stop();
        source.setService(service.ready, {
            Available: available,
            Remotes: remotes,
            Installed: installed
        });
    }

    function updateIfReady(): void {
        if (service.ready)
            update();
    }

    onAvailableChanged: updateIfReady()
    onRemotesChanged: updateIfReady()
    onInstalledChanged: updateIfReady()

    NexusService {
        id: service

        service: "Flatpak"
        onReadyChanged: root.update()
        onLost: {
            if (restart.attempts < 3)
                restart.start();
        }
        // Not a handler with arguments: Qt 6.10 generates code for it that does
        // not compile.
        Component.onCompleted: notified.connect(root.source.notified)
    }

    // The service starts on first use. If it does not answer it is missing.
    Timer {
        id: waiting

        running: true
        interval: 5000
        onTriggered: root.update()
    }

    // A service that stopped only comes back when somebody calls it, and the
    // store offers nothing to click while it is gone.
    Timer {
        id: restart

        property int attempts: 0

        interval: 2000
        onTriggered: {
            attempts += 1;
            if (!service.ready)
                service.call("Search", ["", 1], () => {});
        }
    }

    Connections {
        target: root.source

        function onCallRequested(call: int, method: string, values: list<var>): void {
            service.call(method, values, (error, result) => root.source.reply(call, result, error ? error.name : "", error ? error.message : ""));
        }
    }
}
