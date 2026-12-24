pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI
import Nexus.ShellKit
import Nexus.AppKit

// Everything about one application, and the buttons to install or remove it.
NexusPage {
    id: root

    // Empty while the list is shown. The page keeps the last application, so
    // it does not go blank while it slides away.
    property string openKey

    readonly property bool narrow: width < 560
    readonly property bool flatpak: details.source === "flatpak"
    readonly property bool idle: details.job === 0
    // An application that is not here yet costs a download first.
    readonly property bool showsDownload: details.downloadBytes > 0 && !details.installed

    signal back

    function sizeText(bytes: real): string {
        return Qt.locale().formattedDataSize(bytes, 1, Locale.DataSizeTraditionalFormat);
    }

    onOpenKeyChanged: {
        if (openKey.length === 0)
            return;
        details.key = openKey;
        contentY = 0;
        backButton.forceActiveFocus(Qt.OtherFocusReason);
    }

    ApplicationDetails {
        id: details

        store: Store
    }

    // Name, developer and what can be done.
    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceMd

        NexusIconButton {
            id: backButton

            objectName: "applicationBack"
            Layout.leftMargin: -10
            Layout.topMargin: -Theme.spaceSm
            symbol: "go-previous-symbolic"
            text: qsTr("Back")
            onClicked: root.back()
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: root.narrow ? Theme.spaceMd : Theme.spaceLg

            AppIcon {
                Layout.alignment: Qt.AlignTop
                size: root.narrow ? 64 : 96
                name: details.iconName
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceXs

                NexusLabel {
                    objectName: "applicationName"
                    Layout.fillWidth: true
                    role: NexusLabel.Role.Title
                    font.pixelSize: root.narrow ? 22 : Theme.fontTitle
                    text: details.name
                }

                NexusLabel {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    role: NexusLabel.Role.Secondary
                    text: details.developer
                }

                NexusLabel {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: details.summary
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: root.idle
            spacing: Theme.spaceSm

            NexusButton {
                objectName: "installButton"
                visible: details.known && !details.installed
                enabled: details.sourceReady
                kind: NexusButton.Kind.Primary
                symbol: "download-symbolic"
                text: qsTr("Install")
                onClicked: Store.install(details.key, details.source)
            }

            NexusButton {
                objectName: "openButton"
                visible: details.installed
                kind: NexusButton.Kind.Primary
                symbol: "media-playback-start-symbolic"
                text: qsTr("Open")
                onClicked: AppLauncher.launch(details.desktopId)
            }

            NexusButton {
                objectName: "removeButton"
                visible: details.installed
                enabled: details.sourceReady
                symbol: "edit-delete-symbolic"
                text: qsTr("Remove")
                onClicked: {
                    details.planRemoval();
                    removal.show();
                }
            }

            NexusLabel {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.spaceSm
                visible: details.known && !details.sourceReady
                role: NexusLabel.Role.Secondary
                text: root.flatpak ? qsTr("The Flatpak service is not available.") : qsTr("Ubuntu's package service is not available.")
            }
        }

        RowLayout {
            objectName: "applicationJob"
            Layout.fillWidth: true
            Layout.minimumHeight: Theme.controlHeight
            visible: !root.idle
            spacing: Theme.spaceMd

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                NexusLabel {
                    Layout.fillWidth: true
                    text: details.jobFraction >= 0 ? qsTr("%1, %2 %").arg(details.jobStage).arg(Math.round(details.jobFraction * 100)) : details.jobStage
                }

                NexusProgressBar {
                    Layout.fillWidth: true
                    indeterminate: details.jobFraction < 0
                    value: Math.max(0, details.jobFraction)
                    accessibleName: details.jobStage
                }
            }

            NexusButton {
                objectName: "cancelButton"
                enabled: details.jobCancellable
                text: qsTr("Cancel")
                onClicked: Store.jobs.cancel(details.job)
            }
        }
    }

    // Where it comes from and what that means.
    NexusCard {
        Layout.fillWidth: true

        SegmentedControl {
            objectName: "sourceChoice"
            Layout.fillWidth: true
            visible: details.sources.length > 1
            enabled: root.idle
            accessibleName: qsTr("Source")
            options: [
                {
                    value: 0,
                    label: qsTr("Flatpak")
                },
                {
                    value: 1,
                    label: qsTr("Ubuntu package")
                }
            ]
            currentValue: root.flatpak ? 0 : 1
            onSelected: value => details.source = value === 0 ? "flatpak" : "ubuntu"
        }

        SourceHeading {
            objectName: "sourceMeaning"
            Layout.fillWidth: true
            symbol: root.flatpak ? "package-symbolic" : "applications-system-symbolic"
            title: root.flatpak ? qsTr("Flatpak") : qsTr("Ubuntu package")
            text: root.flatpak ? qsTr("Runs in a sandbox with its own libraries. It can still have access to files or devices that it asks for.") : qsTr("Becomes part of the system and gets its updates with it. It has the same access to your files as you do.")
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceXs
            columns: root.narrow ? 2 : 4
            columnSpacing: Theme.spaceMd
            rowSpacing: Theme.spaceMd
            uniformCellWidths: true

            Fact {
                label: qsTr("Version")
                value: details.version.length > 0 ? details.version : details.loading ? "…" : qsTr("Not stated")
            }

            Fact {
                label: root.showsDownload ? qsTr("Download") : qsTr("Size on disk")
                value: root.showsDownload ? root.sizeText(details.downloadBytes) : details.installedBytes > 0 ? root.sizeText(details.installedBytes) : details.loading ? "…" : qsTr("Not known")
            }

            Fact {
                label: qsTr("Licence")
                value: details.license.length > 0 ? details.license : details.loading ? "…" : qsTr("Not stated")
            }

            Fact {
                label: qsTr("Newest release")
                value: details.released.length > 0 ? details.released : details.loading ? "…" : qsTr("Not stated")
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: details.screenshots.length > 0
        spacing: Theme.spaceSm

        ListView {
            id: strip

            objectName: "screenshots"
            Layout.fillWidth: true
            Layout.preferredHeight: root.narrow ? 180 : 240
            orientation: ListView.Horizontal
            spacing: 12
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            model: details.screenshots
            // Pictures change their width when they arrive and with the window,
            // which can leave a gap before the first one.
            onContentWidthChanged: Qt.callLater(returnToBounds)
            onHeightChanged: Qt.callLater(positionViewAtBeginning)
            T.ScrollBar.horizontal: NexusScrollBar {}

            delegate: ScreenshotThumbnail {
                required property int index
                required property var modelData

                height: strip.height - 12
                maximumWidth: strip.width
                source: modelData.thumbnail
                caption: modelData.caption.length > 0 ? modelData.caption : qsTr("Screenshot %1").arg(index + 1)
                onClicked: viewer.showPicture(index)
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: qsTr("Pictures from %1").arg(details.screenshotHost)
        }
    }

    ColumnLayout {
        objectName: "description"
        Layout.fillWidth: true
        visible: details.description.length > 0
        spacing: 12

        NexusLabel {
            role: NexusLabel.Role.Heading
            text: qsTr("About")
        }

        Repeater {
            model: details.description

            RowLayout {
                id: block

                required property var modelData
                readonly property bool listItem: modelData.kind !== "paragraph"

                Layout.fillWidth: true
                spacing: Theme.spaceSm

                NexusLabel {
                    Layout.alignment: Qt.AlignTop
                    Layout.leftMargin: Theme.spaceSm
                    visible: block.listItem
                    color: Theme.colors.accent
                    text: block.modelData.kind === "bullet" ? "•" : block.modelData.kind
                }

                NexusLabel {
                    Layout.fillWidth: true
                    lineHeight: 1.25
                    text: block.modelData.text
                }
            }
        }
    }

    NexusButton {
        objectName: "homepageButton"
        visible: details.homepage.length > 0
        symbol: "globe-symbolic"
        text: qsTr("Website: %1").arg(details.homepageHost)
        onClicked: AppLauncher.openUrl(details.homepage)
    }

    RemovalDialog {
        id: removal

        details: details
    }

    ScreenshotViewer {
        id: viewer

        pictures: details.screenshots
    }
}
