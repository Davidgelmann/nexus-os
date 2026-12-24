import QtQuick
import Nexus.AppKit
import Nexus.Settings

SidebarWindow {
    id: root

    property bool closeWhenReverted: false
    readonly property DisplaySettings displaySettings: DisplaySettings {
        onStateChanged: {
            if (confirming && root.closeWhenReverted)
                revert();
        }
        onFailed: root.closeWhenReverted = false
        onReverted: {
            if (root.closeWhenReverted)
                root.close();
        }
    }

    title: qsTr("Settings")
    heading: qsTr("Settings")
    // The shell opens pages by these names.
    pages: [
        {
            id: "network",
            label: qsTr("Network"),
            symbol: "network-wireless-symbolic"
        },
        {
            id: "bluetooth",
            label: qsTr("Bluetooth"),
            symbol: "network-bluetooth-symbolic"
        },
        {
            id: "sound",
            label: qsTr("Sound"),
            symbol: "audio-volume-high-symbolic"
        },
        {
            id: "power",
            label: qsTr("Power"),
            symbol: "battery-full-symbolic"
        },
        {
            id: "display",
            label: qsTr("Displays"),
            symbol: "monitor-symbolic"
        },
        {
            id: "appearance",
            label: qsTr("Appearance"),
            symbol: "draw-brush-symbolic"
        },
        {
            id: "desktop",
            label: qsTr("Desktop"),
            symbol: "desktop-symbolic"
        },
        {
            id: "notifications",
            label: qsTr("Notifications"),
            symbol: "notifications-symbolic"
        },
        {
            id: "input",
            label: qsTr("Input"),
            symbol: "input-keyboard-symbolic"
        },
        {
            id: "applications",
            label: qsTr("Applications"),
            symbol: "applications-all-symbolic"
        },
        {
            id: "region",
            label: qsTr("Region"),
            symbol: "globe-symbolic"
        },
        {
            id: "about",
            label: qsTr("About"),
            symbol: "help-about-symbolic"
        }
    ]
    // New display settings that nobody confirmed must not stay behind.
    onClosing: close => {
        if (displaySettings.confirming || displaySettings.applying) {
            close.accepted = false;
            closeWhenReverted = true;
            displaySettings.revert();
        }
    }

    NetworkPage {}

    BluetoothPage {}

    SoundPage {}

    PowerPage {}

    DisplayPage {
        settings: root.displaySettings
    }

    AppearancePage {}

    DesktopPage {}

    NotificationsPage {}

    InputPage {}

    ApplicationsPage {}

    RegionPage {}

    AboutPage {}
}
