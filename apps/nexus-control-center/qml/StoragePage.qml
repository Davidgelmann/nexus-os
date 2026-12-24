pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.UI

// Space on the disks, the disks themselves and what can be cleaned up.
NexusPage {
    id: root

    required property StorageMonitor storage

    property string message
    property bool messageIsError: false

    function report(text: string, isError: bool): void {
        message = text;
        messageIsError = isError;
    }

    function placeName(mountPoint: string): string {
        switch (mountPoint) {
        case "/":
            return qsTr("System");
        case "/home":
            return qsTr("Personal files");
        case "/boot":
        case "/boot/efi":
        case "/efi":
            return qsTr("Startup files");
        default:
            return mountPoint.split("/").pop();
        }
    }

    function busName(bus: string): string {
        switch (bus) {
        case "usb":
            return qsTr("USB");
        case "sdio":
            return qsTr("Memory card");
        case "ieee1394":
            return qsTr("FireWire");
        default:
            return "";
        }
    }

    function diskDetails(disk: var): string {
        return [disk.solidState ? qsTr("Solid state") : qsTr("Hard disk"), busName(disk.bus), disk.removable ? qsTr("Removable") : ""].filter(part => part.length > 0).join(" · ");
    }

    title: qsTr("Storage")

    onVisibleChanged: {
        if (visible) {
            storage.readDisks();
            storage.measure();
        } else {
            message = "";
        }
    }

    Connections {
        target: root.storage

        function onCacheEmptied(bytes: real, failures: int): void {
            const freed = qsTr("%1 freed.").arg(Format.size(bytes));
            root.report(failures === 0 ? freed : qsTr("%1 %2 files could not be removed.").arg(freed).arg(failures), false);
        }

        function onTrashEmptied(): void {
            root.report(qsTr("The trash is empty now."), false);
        }

        function onFailed(message: string): void {
            root.report(message, true);
        }
    }

    MessageBanner {
        Layout.fillWidth: true
        objectName: "storageMessage"
        text: root.message
        error: root.messageIsError
        onDismissed: root.message = ""
    }

    NexusCard {
        Layout.fillWidth: true

        CardHeader {
            symbol: "folder-symbolic"
            text: qsTr("Space")
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: root.storage.fileSystems.length === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("No file system on a disk was found.")
        }

        Repeater {
            model: root.storage.fileSystems

            ColumnLayout {
                id: place

                required property var modelData

                Layout.fillWidth: true
                Layout.bottomMargin: Theme.spaceXs
                spacing: Theme.spaceSm

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceMd

                    NexusLabel {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        wrapMode: Text.NoWrap
                        text: root.placeName(place.modelData.mountPoint)
                    }

                    NexusLabel {
                        text: qsTr("%1 free of %2").arg(Format.size(place.modelData.available)).arg(Format.size(place.modelData.total))
                    }
                }

                UsageBar {
                    Layout.fillWidth: true
                    accessibleName: root.placeName(place.modelData.mountPoint)
                    share: 1 - place.modelData.available / place.modelData.total
                    critical: !place.modelData.readOnly && share > 0.9 && place.modelData.available < 20e9
                }

                NexusLabel {
                    Layout.fillWidth: true
                    role: NexusLabel.Role.Secondary
                    font.pixelSize: Theme.fontCaption
                    text: [place.modelData.mountPoint, place.modelData.type, place.modelData.device, place.modelData.readOnly ? qsTr("read only") : ""].filter((part, index, all) => part.length > 0 && all.indexOf(part) === index).join(" · ")
                }
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "cleanupCard"

        CardHeader {
            symbol: "edit-clear-all-symbolic"
            text: qsTr("Clean up")
        }

        NexusProgressBar {
            Layout.fillWidth: true
            visible: root.storage.cleaning
            indeterminate: true
            accessibleName: qsTr("Cleaning up")
        }

        SettingRow {
            Layout.fillWidth: true
            text: qsTr("Cache")
            description: root.storage.cacheSize < 0 ? root.storage.cacheUsable ? qsTr("Counting…") : qsTr("The cache folder cannot be used, or it also holds other files.") : qsTr("%1 of files that apps can make again.").arg(Format.size(root.storage.cacheSize))

            NexusButton {
                objectName: "emptyCache"
                enabled: root.storage.cacheUsable && root.storage.cacheSize > 0 && !root.storage.cleaning
                text: qsTr("Empty…")
                Accessible.name: qsTr("Empty the cache")
                onClicked: cacheDialog.show()
            }
        }

        SettingRow {
            Layout.fillWidth: true
            text: qsTr("Trash")
            description: root.storage.trashSize < 0 ? qsTr("The size is not known.") : root.storage.trashSize === 0 ? qsTr("Empty.") : qsTr("%1 of deleted files.").arg(Format.size(root.storage.trashSize))

            NexusButton {
                objectName: "emptyTrash"
                enabled: root.storage.trashSize > 0 && !root.storage.cleaning
                text: qsTr("Empty…")
                Accessible.name: qsTr("Empty the trash")
                onClicked: trashDialog.show()
            }
        }
    }

    NexusCard {
        Layout.fillWidth: true

        CardHeader {
            symbol: "drive-harddisk-symbolic"
            text: qsTr("Disks")
        }

        NexusLabel {
            Layout.fillWidth: true
            objectName: "disksText"
            visible: root.storage.disks.length === 0
            role: NexusLabel.Role.Secondary
            text: root.storage.disksKnown ? qsTr("No disk was found.") : qsTr("The disk service (UDisks2) does not answer.")
        }

        Repeater {
            model: root.storage.disks

            NexusListItem {
                id: disk

                required property var modelData

                Layout.fillWidth: true
                flat: true
                symbol: modelData.failing ? "dialog-warning-symbolic" : modelData.removable ? "drive-removable-media-usb-symbolic" : "drive-harddisk-symbolic"
                symbolColor: modelData.failing ? Theme.colors.danger : Theme.colors.textPrimary
                text: modelData.name || qsTr("Disk")
                subtitle: modelData.failing ? qsTr("Reports a fault. Copy your files to another disk.") : root.diskDetails(modelData)

                NexusLabel {
                    text: Format.size(disk.modelData.size)
                }
            }
        }
    }

    NexusDialog {
        id: cacheDialog

        objectName: "cacheDialog"
        title: qsTr("Empty the cache?")
        text: qsTr("Apps make these files again when they need them, so some may start slower next time. Close open apps first.\n\nEverything in this folder is deleted: %1").arg(root.storage.cacheFolder)
        confirmText: qsTr("Empty")
        destructive: true
        onAccepted: root.storage.emptyCache()
    }

    NexusDialog {
        id: trashDialog

        objectName: "trashDialog"
        title: qsTr("Empty the trash?")
        text: qsTr("All files in the trash are deleted for good.")
        confirmText: qsTr("Empty")
        destructive: true
        onAccepted: root.storage.emptyTrash()
    }
}
