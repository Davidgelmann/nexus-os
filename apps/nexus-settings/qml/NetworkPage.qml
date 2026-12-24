pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.ShellKit
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    readonly property var accessPoints: network.list("AccessPoints")
    // The loopback device is not something a person would look for.
    readonly property var connections: network.list("Connections").filter(connection => connection.name !== "lo" && connection.type !== "loopback")
    readonly property var devices: network.list("Devices").filter(device => device.name !== "lo" && device.type !== "loopback")
    readonly property bool networkingOn: network.flag("NetworkingEnabled")
    readonly property bool wifiOn: network.available && network.flag("WifiAvailable") && network.flag("NetworkingEnabled") && network.flag("WifiEnabled")

    // Network name that is being connected right now.
    property string joining
    // Identifiers of saved connections with a running request.
    property var busy: []

    function profileOf(accessPoint: var): var {
        const profiles = connections.filter(connection => words.isWifi(connection.type));
        return profiles.find(profile => profile.name === accessPoint.ssid) ?? (accessPoint.active ? profiles.find(profile => profile.active) : undefined);
    }

    function usable(accessPoint: var): bool {
        return accessPoint.security !== "enterprise" || accessPoint.saved || accessPoint.active;
    }

    function accessPointStatus(accessPoint: var): string {
        if (accessPoint.ssid === joining)
            return qsTr("Connecting…");
        if (accessPoint.active)
            return qsTr("Connected");
        if (!usable(accessPoint))
            return qsTr("Networks with a user name are not supported yet");
        if (accessPoint.saved)
            return qsTr("Saved");
        return accessPoint.security === "none" ? qsTr("Open, not encrypted") : accessPoint.security === "wep" ? qsTr("Secured with WEP, which is out of date") : qsTr("Secured");
    }

    function choose(accessPoint: var, row: Item): void {
        if (joining.length > 0)
            return;
        if (accessPoint.active)
            openMenu(profileOf(accessPoint), row, row.width, row.height);
        else if (accessPoint.saved || ["none", "owe"].includes(accessPoint.security))
            join(accessPoint.ssid, accessPoint.saved ? accessPoint.security : "none", "", false);
        else
            wifiDialog.ask(accessPoint.ssid, accessPoint.security, "");
    }

    // The dialog, when it is open, shows the result. Otherwise the page does.
    function join(ssid: string, security: string, password: string, hidden: bool): void {
        network.error = "";
        joining = ssid;
        network.call("ConnectWifi", [ssid, password, hidden], (problem, result) => {
            joining = "";
            const asked = wifiDialog.open && wifiDialog.busy;
            if (!problem || problem.name === "Cancelled") {
                if (asked)
                    wifiDialog.close();
                return;
            }
            const failure = qsTr("Could not connect to %1.").arg(ssid);
            const rejected = ["Failed", "NotAuthorized", "InvalidArgument"].includes(problem.name);
            const secured = ["wep", "wpa", "wpa3"].includes(security);
            if (asked)
                wifiDialog.fail(rejected && password.length > 0 ? failure + " " + qsTr("Check the password and try again.") : network.describe(failure, problem.name, problem.message));
            else if (rejected && secured && password.length === 0 && visible && !wifiDialog.open)
                wifiDialog.ask(ssid, security, failure + " " + qsTr("The saved password may be wrong. Enter it again."));
            else
                network.error = network.describe(failure, problem.name, problem.message);
        });
    }

    function runFor(uuid: string, method: string, methodArguments: var, failure: string): void {
        busy = [...busy, uuid];
        network.run(method, methodArguments, failure, () => busy = busy.filter(other => other !== uuid));
    }

    function setActive(connection: var, active: bool): void {
        if (active)
            runFor(connection.uuid, "ActivateConnection", [connection.uuid], qsTr("Could not connect to %1.").arg(connection.name));
        else
            runFor(connection.uuid, "DeactivateConnection", [connection.uuid], qsTr("Could not disconnect from %1.").arg(connection.name));
    }

    function openMenu(connection: var, item: Item, x: real, y: real): void {
        if (!connection)
            return;
        connectionMenu.connection = connection;
        connectionMenu.popup(item, x - connectionMenu.preferredWidth, y);
    }

    function connectivityText(): string {
        switch (network.word("Connectivity")) {
        case "full":
            return qsTr("The internet can be reached.");
        case "portal":
            return qsTr("This network wants you to sign in before you can use the internet.");
        case "limited":
            return qsTr("Connected to the network, but the internet cannot be reached.");
        case "none":
            return qsTr("There is no connection to the internet.");
        default:
            return "";
        }
    }

    function stateText(): string {
        if (!network.flag("NetworkingEnabled"))
            return qsTr("Networking is off");
        const name = network.word("PrimaryName");
        switch (network.word("State")) {
        case "connected":
        case "connected-site":
        case "connected-local":
            return name.length > 0 ? qsTr("Connected to %1").arg(name) : qsTr("Connected");
        case "connecting":
            return qsTr("Connecting…");
        case "disconnected":
            return qsTr("Not connected");
        case "asleep":
            return qsTr("Networking is off");
        default:
            return qsTr("Connection state is not known");
        }
    }

    function stateSymbol(): string {
        const type = network.word("PrimaryType");
        if (!network.word("State").startsWith("connected") || !network.flag("NetworkingEnabled"))
            return "network-offline-symbolic";
        return type === "wifi" ? words.strengthSymbol(network.number("PrimaryStrength")) : words.typeSymbol(type);
    }

    objectName: "networkPage"
    title: qsTr("Network")

    NetworkWords {
        id: words
    }

    ServiceClient {
        id: network

        service: "Network"
        onReadyChanged: {
            if (ready)
                return;
            root.joining = "";
            root.busy = [];
        }
    }

    // First scan shortly after the page is shown, then now and then while it
    // stays open. NetworkManager refuses scans that follow too closely, which
    // is no reason to bother anyone.
    Timer {
        id: scan

        property bool first: true

        function start_(): void {
            first = false;
            searching.restart();
            network.call("ScanWifi", [], () => {});
        }

        running: root.visible && root.wifiOn
        repeat: true
        interval: first ? 300 : 30000
        onRunningChanged: first = true
        onTriggered: start_()
    }

    Timer {
        id: searching

        interval: 3000
    }

    MessageBanner {
        objectName: "networkError"
        Layout.fillWidth: true
        error: true
        text: network.error
        onDismissed: network.error = ""
    }

    ServiceNotice {
        client: network
        symbol: "network-offline-symbolic"
        missingText: qsTr("Networks cannot be shown or changed.")
        unavailableTitle: qsTr("NetworkManager is not running")
        unavailableText: qsTr("NEXUS uses NetworkManager for all connections. They appear here when it runs again.")
    }

    ConnectCard {
        objectName: "networkState"
        visible: network.available

        NexusListItem {
            objectName: "networkSummary"
            Layout.fillWidth: true
            flat: true
            symbol: root.stateSymbol()
            symbolColor: network.word("State").startsWith("connected") ? Theme.colors.accent : Theme.colors.textSecondary
            text: root.stateText()
            subtitle: network.flag("NetworkingEnabled") ? root.connectivityText() : ""
            font.weight: Font.DemiBold

            NexusButton {
                objectName: "signIn"
                visible: network.word("Connectivity") === "portal"
                kind: NexusButton.Kind.Primary
                text: qsTr("Sign in")
                // A sign-in page can only answer an address without encryption.
                onClicked: AppLauncher.openUrl("http://connectivity-check.ubuntu.com/")
            }
        }

        SwitchRow {
            switchName: "networkingSwitch"
            service: network
            serviceValue: network.flag("NetworkingEnabled")
            text: qsTr("Networking")
            description: qsTr("Turn off to disconnect wired, wireless and VPN connections")
            onEdited: on => network.write("NetworkingEnabled", on)
        }

        SwitchRow {
            switchName: "wifiSwitch"
            visible: network.flag("WifiAvailable")
            enabled: network.flag("NetworkingEnabled")
            opacity: enabled ? 1 : 0.45
            service: network
            serviceValue: network.flag("WifiEnabled")
            text: qsTr("Wi-Fi")
            onEdited: on => network.write("WifiEnabled", on)
        }

        NexusLabel {
            objectName: "noWifi"
            Layout.fillWidth: true
            visible: !network.flag("WifiAvailable")
            role: NexusLabel.Role.Secondary
            text: qsTr("This computer has no Wi-Fi adapter, or its driver is missing.")
        }
    }

    ConnectCard {
        objectName: "wifiCard"
        visible: root.wifiOn
        title: qsTr("Wi-Fi networks")
        actions: [
            NexusIconButton {
                objectName: "scanButton"
                enabled: !searching.running
                symbol: "view-refresh-symbolic"
                text: qsTr("Search again")
                onClicked: scan.start_()
            }
        ]

        NexusProgressBar {
            Layout.fillWidth: true
            Layout.preferredHeight: 3
            opacity: searching.running ? 1 : 0
            indeterminate: searching.running
            accessibleName: qsTr("Searching for networks")

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: root.accessPoints.length === 0
            role: NexusLabel.Role.Secondary
            text: searching.running ? qsTr("Searching for networks…") : qsTr("No networks found. Move closer to the router or search again.")
        }

        RowList {
            objectName: "accessPoints"
            Layout.leftMargin: -12
            Layout.rightMargin: -12

            Repeater {
                model: KeyedListModel {
                    key: "ssid"
                    rows: root.accessPoints
                }

                NexusListItem {
                    id: accessPointRow

                    required property var entry
                    readonly property bool usable: root.usable(entry)

                    objectName: "network:" + entry.ssid
                    width: parent?.width ?? 0
                    current: entry.active
                    hoverEnabled: usable
                    focusPolicy: usable ? Qt.StrongFocus : Qt.NoFocus
                    enabled: root.joining.length === 0 || root.joining === entry.ssid
                    symbol: words.strengthSymbol(entry.strength)
                    symbolColor: usable ? Theme.colors.textPrimary : Theme.colors.textSecondary
                    text: entry.ssid
                    subtitle: root.accessPointStatus(entry)
                    Accessible.name: text + ", " + subtitle + ", " + words.strengthName(entry.strength)
                    onClicked: {
                        if (usable)
                            root.choose(entry, accessPointRow);
                    }

                    NexusSymbol {
                        objectName: "lock"
                        visible: !["none", "owe"].includes(accessPointRow.entry.security)
                        name: "object-locked-symbolic"
                        size: 16
                        color: Theme.colors.textSecondary
                    }

                    NexusIconButton {
                        id: accessPointMenu

                        objectName: "networkMenu"
                        // Keeps the locks of all rows in one line.
                        opacity: usableMenu ? 1 : 0
                        enabled: usableMenu
                        symbol: "view-more-symbolic"
                        text: qsTr("Options for %1").arg(accessPointRow.entry.ssid)
                        onClicked: root.openMenu(root.profileOf(accessPointRow.entry), accessPointMenu, width, height)

                        readonly property bool usableMenu: root.profileOf(accessPointRow.entry) !== undefined
                    }
                }
            }
        }

        NexusButton {
            objectName: "hiddenNetwork"
            symbol: "list-add-symbolic"
            text: qsTr("Connect to a hidden network")
            enabled: root.joining.length === 0
            onClicked: wifiDialog.ask("", "hidden", "")
        }
    }

    ConnectCard {
        id: savedCard

        readonly property var profiles: root.connections.filter(connection => words.isWifi(connection.type) && !root.accessPoints.some(accessPoint => accessPoint.ssid === connection.name || (accessPoint.active && connection.active)))

        objectName: "savedCard"
        visible: network.available && network.flag("WifiAvailable") && profiles.length > 0
        title: qsTr("Saved networks out of range")

        ConnectionList {
            busy: root.busy
            onActivated: (connection, active) => root.setActive(connection, active)
            onOptionsRequested: (connection, item) => root.openMenu(connection, item, item.width, item.height)
            connections: savedCard.profiles
        }
    }

    ConnectCard {
        id: otherCard

        readonly property var profiles: root.connections.filter(connection => !words.isWifi(connection.type))

        objectName: "wiredCard"
        visible: network.available
        title: qsTr("Wired and VPN")

        NexusLabel {
            Layout.fillWidth: true
            visible: otherCard.profiles.length === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("There are no wired or VPN connections on this computer yet. A wired one is added when you plug in a cable.")
        }

        ConnectionList {
            busy: root.busy
            onActivated: (connection, active) => root.setActive(connection, active)
            onOptionsRequested: (connection, item) => root.openMenu(connection, item, item.width, item.height)
            connections: otherCard.profiles
            canActivate: true
        }
    }

    ConnectCard {
        objectName: "deviceCard"
        visible: network.available && root.devices.length > 0
        title: qsTr("Network devices")

        Repeater {
            model: KeyedListModel {
                key: "name"
                rows: root.devices
            }

            DeviceDetails {
                required property var entry

                objectName: "device:" + entry.name
                symbol: words.typeSymbol(entry.type)
                name: qsTr("%1 (%2)").arg(words.typeName(entry.type)).arg(entry.name)
                status: words.deviceStateText(entry.state)
                hardwareAddress: entry.hardwareAddress
                addresses: entry.addresses
            }
        }
    }

    NexusMenu {
        id: connectionMenu

        property var connection: null
        readonly property bool active: connection?.active === true

        objectName: "connectionMenu"
        preferredWidth: 250
        entries: connection ? [
            {
                id: active ? "disconnect" : "connect",
                label: active ? qsTr("Disconnect") : qsTr("Connect"),
                symbol: active ? "network-disconnect-symbolic" : "network-connect-symbolic",
                enabled: root.networkingOn && !root.busy.includes(connection.uuid)
            },
            {
                id: "autoconnect",
                label: qsTr("Connect automatically"),
                checked: connection.autoconnect === true
            },
            {
                separator: true
            },
            {
                id: "forget",
                label: words.isWifi(connection.type) ? qsTr("Forget…") : qsTr("Delete…"),
                symbol: "edit-delete-symbolic",
                danger: true
            }
        ] : []
        onTriggered: id => {
            const target = connection;
            if (id === "autoconnect")
                root.runFor(target.uuid, "SetAutoconnect", [target.uuid, !target.autoconnect], qsTr("The change was not saved."));
            else if (id === "forget")
                forgetDialog.ask(target);
            else
                root.setActive(target, id === "connect");
        }
    }

    NexusDialog {
        id: forgetDialog

        property var connection: null

        function ask(target: var): void {
            connection = target;
            show();
        }

        objectName: "forgetDialog"
        destructive: true
        title: qsTr("Forget %1?").arg(connection?.name ?? "")
        text: words.isWifi(connection?.type ?? "") ? qsTr("The saved password is deleted. You need it to connect again.") : qsTr("The connection and its settings are deleted from this computer. This cannot be undone.")
        confirmText: words.isWifi(connection?.type ?? "") ? qsTr("Forget") : qsTr("Delete")
        onAccepted: root.runFor(connection.uuid, "ForgetConnection", [connection.uuid], qsTr("%1 was not deleted.").arg(connection.name))
    }

    WifiDialog {
        id: wifiDialog

        onConnectRequested: (ssid, password, hidden) => root.join(ssid, wifiDialog.security, password, hidden)
    }
}
