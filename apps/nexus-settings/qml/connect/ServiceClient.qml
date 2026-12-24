import QtQuick
import Nexus.System

// A system service with what every page needs around it: typed access to its
// values and one message for the last thing that went wrong.
NexusService {
    id: root

    // Shown in a MessageBanner. Empty when nothing is wrong.
    property string error

    // The service did not take a change made with write().
    signal refused

    // The service answers and has the hardware or program it is made for.
    readonly property bool available: ready && values.Available === true
    // Not answering. Starting it on first use takes a moment, so a page says
    // this only after a short wait.
    readonly property bool missing: !ready && !patience.running

    readonly property Timer patience: Timer {
        interval: 2000
        running: true
    }

    function flag(name: string): bool {
        return ready && values[name] === true;
    }

    function number(name: string): real {
        return ready ? Number(values[name] ?? 0) : 0;
    }

    function word(name: string): string {
        return ready ? String(values[name] ?? "") : "";
    }

    function list(name: string): var {
        return ready ? values[name] ?? [] : [];
    }

    // `failure` is a full sentence about what did not work.
    function describe(failure: string, name: string, message: string): string {
        switch (name) {
        case "NotAuthorized":
            return failure + " " + qsTr("You do not have permission to do this.");
        case "NotAvailable":
            return failure + " " + qsTr("The device or service is not available right now.");
        case "NotFound":
            return failure + " " + qsTr("It is no longer there.");
        case "Busy":
            return failure + " " + qsTr("Something else is still running. Try again in a moment.");
        case "NoReply":
        case "Timeout":
        case "ServiceUnknown":
        case "Disconnected":
            return failure + " " + qsTr("The system service did not answer. Try again.");
        default:
            return message.length > 0 ? failure + " " + qsTr("Details: %1").arg(message) : failure + " " + qsTr("Try again.");
        }
    }

    // Calls a method. A failure is shown, except when the person cancelled.
    // `finished` is optional and runs in both cases.
    function run(method: string, methodArguments: var, failure: string, finished: var): void {
        error = "";
        call(method, methodArguments, (problem, result) => {
            if (problem && problem.name !== "Cancelled")
                error = describe(failure, problem.name, problem.message);
            if (finished)
                finished();
        });
    }

    function write(property: string, value: var): void {
        error = "";
        set(property, value, problem => {
            if (!problem)
                return;
            error = describe(qsTr("The change was not applied."), problem.name, problem.message);
            refused();
        });
    }
}
