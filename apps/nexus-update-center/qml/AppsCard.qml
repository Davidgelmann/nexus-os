pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Flatpak applications. They update on their own, without a restart.
SmoothCard {
    id: root

    required property AppUpdates apps

    readonly property int phase: apps.phase
    readonly property bool working: [AppUpdates.Connecting, AppUpdates.Refreshing, AppUpdates.Updating, AppUpdates.Working].includes(phase)

    readonly property string summary: {
        switch (phase) {
        case AppUpdates.Connecting:
            return qsTr("Asking for the installed applications.");
        case AppUpdates.Unavailable:
            if (apps.busy)
                return qsTr("The service stopped while it was working. This continues when it is back.");
            return apps.ready ? qsTr("Flatpak is not set up on this computer, so there are no applications to update here.") : qsTr("The NEXUS application service is not running, so applications can't be updated here.");
        case AppUpdates.Refreshing:
            return qsTr("Looking for updates.");
        case AppUpdates.Updating:
            return qsTr("Updating. Applications that are open use the new version after you start them again.");
        case AppUpdates.Working:
            return qsTr("Another program is installing or removing an application.");
        case AppUpdates.Failed:
            return Phrases.advice(apps.failureName) || (apps.failedAction === "refresh" ? qsTr("Looking for updates did not work. Check your internet connection, then try again.") : qsTr("Not everything was updated. The applications still work in their old version. Check your internet connection and the free disk space, then try again."));
        case AppUpdates.Available:
            return [Phrases.count(apps.updates.length, qsTr("1 update"), qsTr("%1 updates")), apps.totalBytes > 0 ? qsTr("%1 to download").arg(Phrases.size(apps.totalBytes)) : "", qsTr("no restart needed")].filter(text => text.length > 0).join(" · ");
        case AppUpdates.NotChecked:
            return qsTr("No updates are known. Look for updates to be sure.");
        default:
            return qsTr("No updates found for your applications.");
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceMd

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs

            NexusLabel {
                Layout.fillWidth: true
                role: NexusLabel.Role.Heading
                text: qsTr("Applications")
            }

            FadingLabel {
                objectName: "appsText"
                Layout.fillWidth: true
                role: NexusLabel.Role.Secondary
                text: root.summary
            }
        }

        NexusButton {
            objectName: "updateApps"
            // One source that does not answer must not hold back the others.
            visible: root.phase === AppUpdates.Available || (root.phase === AppUpdates.Failed && root.apps.failedAction === "refresh" && root.apps.updates.length > 0)
            text: qsTr("Update all")
            onClicked: root.apps.update([])
        }

        NexusButton {
            objectName: "retryApps"
            visible: root.phase === AppUpdates.Failed
            text: qsTr("Try again")
            onClicked: root.apps.retry()
        }

        NexusIconButton {
            objectName: "refreshApps"
            visible: [AppUpdates.NotChecked, AppUpdates.UpToDate, AppUpdates.Available].includes(root.phase)
            symbol: "view-refresh-symbolic"
            text: qsTr("Look for application updates")
            onClicked: root.apps.refresh()
        }

        NexusButton {
            objectName: "cancelApps"
            visible: root.apps.cancellable && root.phase !== AppUpdates.Working
            enabled: !root.apps.cancelling
            text: root.apps.cancelling ? qsTr("Stopping…") : qsTr("Cancel")
            onClicked: root.apps.cancelJob()
        }
    }

    NexusProgressBar {
        Layout.fillWidth: true
        visible: root.working
        accessibleName: root.summary
        indeterminate: root.apps.fraction < 0
        value: Math.max(0, root.apps.fraction)
    }

    NexusLabel {
        Layout.fillWidth: true
        visible: root.working && text.length > 0
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
        text: Phrases.stage(root.apps.stage)
    }

    NexusLabel {
        Layout.fillWidth: true
        visible: root.phase === AppUpdates.Failed && root.apps.failureMessage.length > 0
        role: NexusLabel.Role.Secondary
        font.pixelSize: Theme.fontCaption
        maximumLineCount: 5
        elide: Text.ElideRight
        text: qsTr("Details: %1").arg(root.apps.failureMessage)
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.apps.available && root.apps.updates.length > 0
        spacing: Theme.spaceXs

        Repeater {
            model: root.apps.updates

            RowLayout {
                id: row

                required property var modelData

                Layout.fillWidth: true
                Layout.minimumHeight: Theme.controlHeight + Theme.spaceSm
                spacing: 12

                // NexusIcon does not load with Qt 6.10, so this uses its provider.
                Image {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    source: "image://icon/" + encodeURIComponent(row.modelData.id || "application-x-executable")
                    sourceSize: Qt.size(32 * Screen.devicePixelRatio, 32 * Screen.devicePixelRatio)
                    fillMode: Image.PreserveAspectFit
                    Accessible.ignored: true
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    NexusLabel {
                        Layout.fillWidth: true
                        text: row.modelData.name
                    }

                    NexusLabel {
                        Layout.fillWidth: true
                        visible: row.modelData.bytes > 0
                        role: NexusLabel.Role.Secondary
                        font.pixelSize: Theme.fontCaption
                        text: qsTr("%1 to download").arg(Phrases.size(row.modelData.bytes))
                    }
                }

                NexusButton {
                    visible: root.apps.updates.length > 1 && root.phase === AppUpdates.Available
                    text: qsTr("Update")
                    Accessible.name: qsTr("Update %1").arg(row.modelData.name)
                    onClicked: root.apps.update([row.modelData.ref])
                }
            }
        }
    }
}
