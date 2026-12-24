import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.System
import Nexus.UI

StepPage {
    id: root

    property bool storeFound: false

    readonly property bool usable: service.ready && service.values.Available === true
    readonly property var flathub: (service.values.Remotes ?? []).find(remote => remote.name === "flathub")
    // The service can answer before its list of sources is up to date.
    readonly property bool turnedOn: usable && (flathub ? flathub.enabled === true : confirmed)
    property bool confirmed: false
    property bool working: false
    property string problem

    signal storeRequested

    function turnOn(): void {
        if (working)
            return;
        working = true;
        problem = "";
        service.call("EnableFlathub", [], (error, result) => {
            root.working = false;
            root.confirmed = !error;
            if (error)
                root.problem = root.explain(error.name);
        });
    }

    function explain(name: string): string {
        switch (name) {
        case "NotAuthorized":
            return qsTr("Flathub is still off, because permission was not given. Try again and confirm with your password.");
        case "NotAvailable":
        case "ServiceUnknown":
        case "NoReply":
            return qsTr("The Flatpak service did not answer. Try again in a moment.");
        case "Busy":
            return qsTr("Flatpak is busy with something else. Try again in a moment.");
        default:
            return qsTr("Flathub could not be turned on. Check the internet connection and try again.");
        }
    }

    symbol: "applications-all-symbolic"
    heading: qsTr("Find applications")
    text: qsTr("Flathub is an online catalogue with thousands of applications for Linux, run by its own community.")

    NexusService {
        id: service

        service: "Flatpak"
    }

    StatusRow {
        objectName: "flathubState"
        Layout.fillWidth: true
        symbol: root.turnedOn ? "applications-all-symbolic" : root.usable ? "cloud-download-symbolic" : "help-about-symbolic"
        title: root.turnedOn ? qsTr("Flathub is on") : root.working ? qsTr("Turning on Flathub") : root.usable ? qsTr("Flathub is off") : qsTr("Flathub cannot be set up now")
        text: root.turnedOn ? root.storeFound ? qsTr("Its applications are in the Store.") : qsTr("Its applications can be installed now.") : root.working ? qsTr("You may be asked for your password.") : root.usable ? qsTr("Turning it on adds it as a source. Nothing is installed.") : service.ready ? qsTr("Flatpak does not work on this computer.") : qsTr("The NEXUS Flatpak service does not answer. You can go on without it.")
        good: root.turnedOn
        busy: root.working
    }

    MessageBanner {
        objectName: "flathubProblem"
        Layout.fillWidth: true
        error: true
        text: root.problem
        onDismissed: root.problem = ""
    }

    GridLayout {
        Layout.alignment: Qt.AlignHCenter
        Layout.fillWidth: root.width < 500
        columns: root.width < 500 ? 1 : 2
        columnSpacing: Theme.spaceSm
        rowSpacing: Theme.spaceSm

        NexusButton {
            objectName: "enableFlathub"
            Layout.fillWidth: true
            visible: root.usable && !root.turnedOn
            enabled: !root.working
            symbol: "cloud-download-symbolic"
            text: qsTr("Turn on Flathub")
            onClicked: root.turnOn()
        }

        NexusButton {
            objectName: "openStore"
            Layout.fillWidth: true
            visible: root.storeFound
            symbol: "applications-all-symbolic"
            text: qsTr("Open the Store")
            onClicked: root.storeRequested()
        }
    }
}
