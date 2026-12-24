import QtQuick

// Names and symbols for what the network service reports.
QtObject {
    function isWifi(type: string): bool {
        return type === "wifi" || type === "802-11-wireless";
    }

    function isWired(type: string): bool {
        return type === "ethernet" || type === "802-3-ethernet";
    }

    function isVpn(type: string): bool {
        return type === "vpn" || type === "wireguard";
    }

    function typeName(type: string): string {
        return isWifi(type) ? qsTr("Wi-Fi") : isWired(type) ? qsTr("Wired") : isVpn(type) ? qsTr("VPN") : qsTr("Other");
    }

    function typeSymbol(type: string): string {
        return isWifi(type) ? "network-wireless-symbolic" : isVpn(type) ? "network-vpn-symbolic" : "network-wired-symbolic";
    }

    function strengthSymbol(strength: int): string {
        const level = strength >= 80 ? "excellent" : strength >= 55 ? "good" : strength >= 30 ? "ok" : strength >= 5 ? "weak" : "none";
        return "network-wireless-signal-" + level + "-symbolic";
    }

    function strengthName(strength: int): string {
        return strength >= 80 ? qsTr("excellent signal") : strength >= 55 ? qsTr("good signal") : strength >= 30 ? qsTr("fair signal") : qsTr("weak signal");
    }

    function deviceStateText(state: string): string {
        switch (state) {
        case "connected":
        case "activated":
            return qsTr("Connected");
        case "disconnected":
            return qsTr("Not connected");
        case "connecting":
            return qsTr("Connecting…");
        case "unavailable":
            return qsTr("Not available, for example because no cable is plugged in");
        case "unmanaged":
            return qsTr("Managed by another program");
        case "failed":
            return qsTr("Connection failed");
        case "deactivating":
        case "disconnecting":
            return qsTr("Disconnecting…");
        default:
            return state.replace(/-/g, " ");
        }
    }
}
