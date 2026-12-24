import QtQuick
import QtQuick.Layouts
import Nexus.System
import Nexus.UI

StepPage {
    id: root

    readonly property var network: service.values
    readonly property bool usable: service.ready && network.Available === true
    readonly property string networkState: usable ? network.State : ""
    readonly property bool connected: networkState === "connected"
    readonly property bool online: connected && network.Connectivity !== "portal" && network.Connectivity !== "limited" && network.Connectivity !== "none"

    readonly property string stateSymbol: {
        if (!service.ready)
            return "help-about-symbolic";
        if (!usable || networkState === "asleep")
            return "network-offline-symbolic";
        if (networkState === "connecting")
            return "network-connect-symbolic";
        if (networkState === "disconnected" || networkState === "unknown")
            return "network-disconnect-symbolic";
        switch (network.PrimaryType) {
        case "wifi":
            return "network-wireless-connected-" + ["00", "25", "50", "75", "100"][Math.max(0, Math.min(4, Math.round(network.PrimaryStrength / 25)))] + "-symbolic";
        case "vpn":
            return "network-vpn-symbolic";
        default:
            return "network-wired-symbolic";
        }
    }

    readonly property string stateTitle: {
        if (!service.ready)
            return qsTr("Network state unknown");
        if (!usable)
            return qsTr("Networking is not available");
        if (network.NetworkingEnabled === false || networkState === "asleep")
            return qsTr("Networking is off");
        switch (networkState) {
        case "connected":
            if (network.Connectivity === "portal")
                return qsTr("Sign-in needed");
            return online ? qsTr("You are connected") : qsTr("Connected without internet");
        case "connecting":
            return qsTr("Connecting");
        case "connected-local":
        case "connected-site":
            return qsTr("Connected without internet");
        case "disconnected":
            return qsTr("Not connected");
        default:
            return qsTr("Network state unknown");
        }
    }

    readonly property string stateText: {
        if (!service.ready)
            return qsTr("The NEXUS network service does not answer. You can go on and connect later.");
        if (!usable)
            return qsTr("NetworkManager is not running, so this computer cannot connect.");
        if (network.NetworkingEnabled === false || networkState === "asleep")
            return qsTr("Turn it on in the network settings.");
        if (connected && network.Connectivity === "portal")
            return qsTr("This network wants you to sign in on a web page before you can use the internet.");
        if (networkState === "connecting")
            return qsTr("This usually takes a few seconds.");
        if (networkState === "disconnected")
            return network.WifiAvailable ? qsTr("Choose a Wi-Fi network in the network settings, or plug in a cable.") : qsTr("Plug in a network cable.");
        return network.PrimaryName ?? "";
    }

    symbol: "globe-symbolic"
    heading: qsTr("Get connected")
    text: qsTr("New applications and updates come over the internet.")

    NexusService {
        id: service

        service: "Network"
    }

    StatusRow {
        objectName: "networkState"
        Layout.fillWidth: true
        symbol: root.stateSymbol
        title: root.stateTitle
        text: root.stateText
        good: root.online
        busy: root.networkState === "connecting"
    }

    NexusButton {
        objectName: "networkSettings"
        Layout.alignment: Qt.AlignHCenter
        visible: root.usable && !root.online && Setup.networkSettingsAvailable
        symbol: "configure-symbolic"
        text: qsTr("Open network settings")
        onClicked: failure.visible = !Setup.openNetworkSettings()
    }

    NexusLabel {
        id: failure

        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        visible: false
        color: Theme.colors.danger
        text: qsTr("Settings could not be started. Open it from the applications instead.")
    }
}
