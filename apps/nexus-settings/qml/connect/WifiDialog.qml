import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.Settings

// Asks for the password of a Wi-Fi network, or for the name and password of a
// hidden one. It stays open while the connection is made, so that a wrong
// password can be corrected.
NexusDialog {
    id: root

    property string ssid
    // Security of the network as the service calls it. "hidden": not known.
    property string security
    property string problem
    property bool busy: false

    readonly property bool hiddenNetwork: security === "hidden"
    readonly property string networkName: hiddenNetwork ? nameField.text : ssid

    signal connectRequested(string ssid, string password, bool hidden)

    function ask(network: string, networkSecurity: string, reason: string): void {
        ssid = network;
        security = networkSecurity;
        problem = reason;
        busy = false;
        nameField.clear();
        forgetPassword();
        passwordField.revealed = false;
        show();
        (hiddenNetwork ? nameField : passwordField).forceActiveFocus(Qt.PopupFocusReason);
    }

    function fail(reason: string): void {
        busy = false;
        problem = reason;
        passwordField.selectAll();
        passwordField.forceActiveFocus(Qt.OtherFocusReason);
    }

    // clear() would keep the text for Undo.
    function forgetPassword(): void {
        passwordField.text = "";
    }

    function byteLength(text: string): int {
        let bytes = 0;
        for (const character of text) {
            const code = character.codePointAt(0);
            bytes += code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
        }
        return bytes;
    }

    function validPassword(password: string): bool {
        const length = byteLength(password);
        const wpa = (length >= 8 && length <= 63) || /^[0-9a-fA-F]{64}$/.test(password);
        switch (security) {
        case "wep":
            return length === 5 || length === 13 || /^([0-9a-fA-F]{10}|[0-9a-fA-F]{26})$/.test(password);
        case "wpa3":
            // WPA3 has no lower limit.
            return length >= 1 && (length <= 63 || wpa);
        case "hidden":
            return length === 0 || wpa;
        default:
            return wpa;
        }
    }

    objectName: "wifiDialog"
    title: hiddenNetwork ? qsTr("Connect to a hidden network") : qsTr("Connect to %1").arg(ssid)
    text: hiddenNetwork ? qsTr("Enter the name exactly as it was set up on the router.") : ""
    confirmText: busy ? qsTr("Connecting…") : qsTr("Connect")
    cancelText: busy ? qsTr("Close") : qsTr("Cancel")
    confirmEnabled: !busy && validPassword(passwordField.text) && (!hiddenNetwork || (nameField.text.length > 0 && byteLength(nameField.text) <= 32))
    closeOnAccept: false
    onAccepted: {
        problem = "";
        busy = true;
        // The button that was pressed is disabled now.
        passwordField.forceActiveFocus(Qt.OtherFocusReason);
        connectRequested(networkName, passwordField.text, hiddenNetwork);
    }
    onClosed: forgetPassword()

    NexusTextField {
        id: nameField

        objectName: "networkName"
        Layout.fillWidth: true
        visible: root.hiddenNetwork
        placeholderText: qsTr("Network name")
        readOnly: root.busy
        onAccepted: passwordField.forceActiveFocus(Qt.TabFocusReason)
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        PasswordField {
            id: passwordField

            objectName: "password"
            Layout.fillWidth: true
            placeholderText: qsTr("Password")
            readOnly: root.busy
            invalid: root.problem.length > 0
            onTextEdited: root.problem = ""
            onAccepted: root.accept()
        }

        NexusLabel {
            objectName: "wifiProblem"
            Layout.fillWidth: true
            visible: text.length > 0
            color: root.problem.length > 0 ? Theme.colors.danger : Theme.colors.textSecondary
            font.pixelSize: Theme.fontCaption
            text: {
                if (root.problem.length > 0)
                    return root.problem;
                switch (root.security) {
                case "wep":
                    return qsTr("5 or 13 characters, or 10 or 26 hexadecimal digits. This network uses WEP, which is not secure.");
                case "wpa3":
                    return "";
                case "hidden":
                    return qsTr("8 to 63 characters, or 64 hexadecimal digits. Leave it empty for an open network.");
                default:
                    return qsTr("8 to 63 characters, or 64 hexadecimal digits");
                }
            }
            Accessible.role: root.problem.length > 0 ? Accessible.AlertMessage : Accessible.StaticText
        }
    }

    NexusProgressBar {
        Layout.fillWidth: true
        visible: root.busy
        indeterminate: true
        accessibleName: qsTr("Connecting")
    }
}
