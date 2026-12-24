pragma Singleton

import QtQuick
import Nexus.System

// What the panel shows of the system, taken from the NEXUS services. Each
// `has` property is false while the service or the hardware is missing.
QtObject {
    id: root

    readonly property NexusService network: NexusService {
        service: "Network"
    }
    readonly property NexusService audio: NexusService {
        service: "Audio"
    }
    readonly property NexusService power: NexusService {
        service: "Power"
    }
    readonly property NexusService bluetooth: NexusService {
        service: "Bluetooth"
    }
    readonly property NexusService recovery: NexusService {
        service: "Recovery"
    }

    // The computer runs from a snapshot that was picked in the boot menu.
    readonly property bool inSnapshot: (recovery.values.BootedSnapshot ?? "") !== ""

    readonly property bool hasNetwork: network.values.Available ?? false
    readonly property bool hasWifi: hasNetwork && (network.values.WifiAvailable ?? false)
    readonly property bool wifiEnabled: network.values.WifiEnabled ?? false
    readonly property string networkType: network.values.PrimaryType ?? ""
    readonly property string networkName: network.values.PrimaryName ?? ""
    readonly property bool connecting: network.values.State === "connecting"
    readonly property string networkGlyph: {
        switch (networkType) {
        case "wifi":
            return "wifi-" + Math.min(3, Math.floor(strength / 25));
        case "vpn":
            return "vpn";
        case "ethernet":
        case "other":
            return "wired";
        default:
            return hasWifi ? (wifiEnabled ? "wifi-0" : "wifi-off") : "wired-off";
        }
    }
    readonly property int strength: network.values.PrimaryStrength ?? 0
    readonly property string networkText: {
        if (connecting)
            return qsTr("Connecting");
        if (networkType === "")
            return qsTr("Not connected");
        if (network.values.Connectivity === "portal")
            return qsTr("%1, sign-in needed").arg(networkName);
        if (network.values.Connectivity === "none" || network.values.Connectivity === "limited")
            return qsTr("%1, no internet").arg(networkName);
        return networkName;
    }

    readonly property bool hasAudio: (audio.values.Available ?? false) && (audio.values.Outputs ?? []).length > 0
    readonly property real volume: audio.values.Volume ?? 0
    readonly property bool muted: audio.values.Muted ?? false
    readonly property string volumeGlyph: muted || volume <= 0 ? "volume-mute" : volume < 0.34 ? "volume-low" : volume < 0.67 ? "volume-medium" : "volume-high"
    readonly property string volumeText: muted ? qsTr("Muted") : qsTr("Volume %1 %").arg(Math.round(volume * 100))

    readonly property bool hasPower: power.values.Available ?? false
    readonly property bool hasBattery: hasPower && (power.values.HasBattery ?? false)
    readonly property real percentage: power.values.Percentage ?? 0
    readonly property bool charging: power.values.State === "charging"
    readonly property bool hasBrightness: power.values.HasBacklight ?? false
    readonly property real brightness: power.values.Brightness ?? 0
    readonly property var profiles: power.values.Profiles ?? []
    readonly property string profile: power.values.Profile ?? ""
    readonly property var actions: power.values.Actions ?? []
    readonly property string batteryText: {
        const level = qsTr("%1 %").arg(Math.round(percentage));
        const left = duration(charging ? power.values.SecondsToFull : power.values.SecondsToEmpty);
        switch (power.values.State) {
        case "charging":
            return left === "" ? qsTr("%1, charging").arg(level) : qsTr("%1, full in %2").arg(level).arg(left);
        case "full":
            return qsTr("Fully charged");
        case "pending-charge":
            return qsTr("%1, plugged in").arg(level);
        default:
            return left === "" ? level : qsTr("%1, %2 left").arg(level).arg(left);
        }
    }

    readonly property bool hasBluetooth: bluetooth.values.Available ?? false
    readonly property bool bluetoothEnabled: bluetooth.values.Enabled ?? false
    readonly property string bluetoothText: {
        if (!bluetoothEnabled)
            return qsTr("Off");
        const connected = (bluetooth.values.Devices ?? []).filter(device => device.connected);
        return connected.length === 0 ? qsTr("On") : connected.length === 1 ? connected[0].name : qsTr("%1 devices").arg(connected.length);
    }

    // The levels that `steer` is changing, and the value that comes next.
    readonly property var waiting: ({})

    function duration(seconds: var): string {
        const minutes = Math.round(Number(seconds ?? 0) / 60);
        if (minutes <= 0)
            return "";
        const hours = Math.floor(minutes / 60);
        return hours === 0 ? qsTr("%1 min").arg(minutes) : qsTr("%1 h %2 min").arg(hours).arg(minutes % 60);
    }

    // Moves a level. A slider moves faster than a service answers, so while one
    // change is on its way only the newest value waits, not all of them.
    function steer(service: NexusService, name: string, value: real): void {
        const key = `${service.service}.${name}`;
        if (key in waiting) {
            waiting[key] = value;
            return;
        }
        waiting[key] = undefined;
        service.set(name, value, error => {
            const next = waiting[key];
            delete waiting[key];
            if (error)
                console.warn(`Cannot change ${key}: ${error.name}: ${error.message}`);
            if (next !== undefined)
                steer(service, name, next);
        });
    }

    // `value` may go past the ends, for example while scrolling.
    function setVolume(value: real): void {
        if (muted && value > volume)
            audio.set("Muted", false);
        steer(audio, "Volume", Math.max(0, Math.min(1, value)));
    }

    function setBrightness(value: real): void {
        // A completely dark screen would be hard to undo.
        steer(power, "Brightness", Math.max(0.01, Math.min(1, value)));
    }
}
