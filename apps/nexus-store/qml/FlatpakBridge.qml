import QtQuick
import Nexus.System

// The only place that talks to the NEXUS Flatpak service. FlatpakSource decides
// what to call and this passes it on.
Item {
    id: root

    required property FlatpakSource source

    function update(): void {
        if (service.ready)
            waiting.stop();
        source.setService(service.ready, service.values);
    }

    NexusService {
        id: service

        service: "Flatpak"
        onReadyChanged: root.update()
        onValuesChanged: {
            if (ready)
                root.update();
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

    Connections {
        target: root.source

        function onCallRequested(call: int, method: string, values: list<var>): void {
            service.call(method, values, (error, result) => root.source.reply(call, result, error ? error.name : "", error ? error.message : ""));
        }
    }
}
