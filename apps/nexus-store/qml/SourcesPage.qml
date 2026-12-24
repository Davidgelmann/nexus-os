pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

NexusPage {
    id: root

    readonly property string flathub: Store.flatpak?.flathub ?? "missing"

    function countText(count: int): string {
        return count === 1 ? qsTr("1 application in the catalogue") : qsTr("%1 applications in the catalogue").arg(count.toLocaleString(Qt.locale(), "f", 0));
    }

    title: qsTr("Sources")

    NexusCard {
        Layout.fillWidth: true

        SourceHeading {
            Layout.fillWidth: true
            symbol: "package-symbolic"
            title: qsTr("Flatpak")
            text: qsTr("Applications run in a sandbox with their own libraries. Each one states what it may access.")
        }

        MessageBanner {
            Layout.fillWidth: true
            dismissible: false
            text: Store.flatpakReady || Store.checkingSources ? "" : qsTr("The Flatpak service is not available. Flatpak applications can not be installed or removed now.")
        }

        SettingRow {
            Layout.fillWidth: true
            visible: Store.flatpakReady && root.flathub !== "enabled"
            text: qsTr("Flathub")
            description: root.flathub === "missing" ? qsTr("The largest collection of Flatpak applications. It is not set up.") : qsTr("Flathub is set up but turned off. To turn it on, run \"flatpak remote-modify --enable flathub\" in a terminal.")

            NexusButton {
                objectName: "addFlathub"
                visible: root.flathub === "missing"
                enabled: !Store.refreshing
                kind: NexusButton.Kind.Primary
                text: qsTr("Add Flathub")
                onClicked: Store.enableFlathub()
            }
        }

        Repeater {
            model: Store.flatpakReady ? Store.flatpak?.remotes : []

            SettingRow {
                id: remote

                required property var modelData

                Layout.fillWidth: true
                text: modelData.title ? modelData.title : modelData.name
                description: modelData.url

                NexusLabel {
                    role: NexusLabel.Role.Secondary
                    text: remote.modelData.enabled ? qsTr("On") : qsTr("Off")
                }
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: Store.flatpakReady
            text: qsTr("Catalogue")
            description: Store.flatpakCount > 0 ? root.countText(Store.flatpakCount) : qsTr("Not downloaded yet")

            NexusButton {
                objectName: "refreshFlatpak"
                enabled: !Store.refreshing
                symbol: "view-refresh-symbolic"
                text: qsTr("Refresh")
                onClicked: Store.refresh("flatpak")
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true

        SourceHeading {
            Layout.fillWidth: true
            symbol: "applications-system-symbolic"
            title: qsTr("Ubuntu packages")
            text: qsTr("Applications become part of the system and share its libraries. They have the same access to your files as you do.")
        }

        MessageBanner {
            Layout.fillWidth: true
            dismissible: false
            text: Store.ubuntuReady || Store.checkingSources ? "" : qsTr("Ubuntu's package service is not available. Packages can not be installed or removed now.")
        }

        SettingRow {
            Layout.fillWidth: true
            visible: Store.ubuntuReady
            text: qsTr("Catalogue")
            description: Store.ubuntuCount > 0 ? root.countText(Store.ubuntuCount) : qsTr("Not downloaded yet")

            NexusButton {
                objectName: "refreshUbuntu"
                enabled: !Store.refreshing
                symbol: "view-refresh-symbolic"
                text: qsTr("Refresh")
                onClicked: Store.refresh("ubuntu")
            }
        }
    }
}
