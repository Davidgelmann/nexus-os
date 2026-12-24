import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.Settings

// Asks what a Bluetooth device wants to know while it is paired. Requests of
// several devices are shown one after the other.
NexusDialog {
    id: root

    required property ServiceClient client
    // Requests as { address, kind, code }. The first one is shown.
    property var requests: []

    readonly property var request: requests[0] ?? ({
            address: "",
            kind: "",
            code: ""
        })
    readonly property string kind: request.kind
    readonly property bool typing: kind === "enter-pin" || kind === "enter-passkey"
    readonly property string deviceName: {
        const device = client.list("Devices").find(candidate => candidate.address === request.address);
        return device && device.name.length > 0 ? device.name : request.address;
    }

    function add(address: string, requestKind: string, code: string): void {
        if (!["confirm", "show", "enter-pin", "enter-passkey", "authorize"].includes(requestKind)) {
            console.warn("Unknown kind of pairing request:", requestKind);
            return;
        }
        const others = requests.filter(candidate => candidate.address !== address);
        const next = {
            address: address,
            kind: requestKind,
            code: code
        };
        // A device sends its passkey again for every typed digit.
        requests = request.address === address ? [next, ...others] : [...others, next];
        present();
    }

    function finish(address: string): void {
        requests = requests.filter(candidate => candidate.address !== address);
        present();
    }

    function present(): void {
        if (requests.length === 0) {
            close();
            return;
        }
        field.clear();
        show();
        if (typing)
            field.forceActiveFocus(Qt.PopupFocusReason);
    }

    function answer(accept: bool): void {
        const address = request.address;
        const code = accept && typing ? field.text : "";
        if (kind === "show")
            client.run("CancelPairing", [address], qsTr("Pairing could not be cancelled."), null);
        else
            client.run("AnswerPairing", [address, accept, code], qsTr("The answer did not reach %1.").arg(deviceName), null);
        finish(address);
    }

    objectName: "pairingDialog"
    closeOnAccept: false
    title: kind === "authorize" ? qsTr("Allow %1 to connect?").arg(deviceName) : qsTr("Pair with %1").arg(deviceName)
    text: {
        switch (kind) {
        case "confirm":
            return qsTr("Does %1 show the same code?").arg(deviceName);
        case "show":
            return qsTr("Type this code on %1, then press Enter there.").arg(deviceName);
        case "enter-pin":
            return qsTr("Enter the PIN of %1. It is often in the manual, or 0000 or 1234.").arg(deviceName);
        case "enter-passkey":
            return qsTr("Enter the number that %1 shows.").arg(deviceName);
        default:
            return qsTr("Only allow this if you started pairing on that device.");
        }
    }
    confirmText: {
        switch (kind) {
        case "confirm":
            return qsTr("Codes match");
        case "show":
            return qsTr("Cancel pairing");
        case "authorize":
            return qsTr("Allow");
        default:
            return qsTr("Pair");
        }
    }
    cancelText: kind === "show" ? "" : kind === "authorize" ? qsTr("Do not allow") : qsTr("Cancel")
    destructive: kind === "show"
    confirmEnabled: !typing || field.acceptableInput
    onAccepted: answer(kind !== "show")
    onRejected: answer(false)

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: codeLabel.implicitHeight + 2 * Theme.spaceMd
        visible: root.request.code.length > 0 && !root.typing && root.kind !== "authorize"
        radius: Theme.radiusLg
        color: Theme.colors.accentSubtle

        NexusLabel {
            id: codeLabel

            objectName: "pairingCode"
            anchors.centerIn: parent
            role: NexusLabel.Role.Title
            font.letterSpacing: 6
            // The spacing after the last digit would push the code off centre.
            leftPadding: 6
            text: root.request.code
            // Digit by digit, not as one large number.
            Accessible.name: text.split("").join(" ")
        }
    }

    NexusTextField {
        id: field

        objectName: "pairingField"
        Layout.fillWidth: true
        visible: root.typing
        placeholderText: root.kind === "enter-passkey" ? qsTr("Number with up to 6 digits") : qsTr("PIN")
        inputMethodHints: root.kind === "enter-passkey" ? Qt.ImhDigitsOnly : Qt.ImhNoPredictiveText
        validator: RegularExpressionValidator {
            regularExpression: root.kind === "enter-passkey" ? /[0-9]{1,6}/ : /.{1,16}/
        }
        onAccepted: root.accept()
    }
}
