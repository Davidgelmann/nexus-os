import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Whether there is a way back after a bad update, and how to use it.
NexusCard {
    id: root

    required property SystemUpdates updates
    required property UpdateOptions options
    required property string unsupportedReason
    required property bool canOpenRecovery
    required property real now

    signal openRequested

    NexusLabel {
        Layout.fillWidth: true
        role: NexusLabel.Role.Heading
        text: qsTr("If an update goes wrong")
    }

    NexusLabel {
        objectName: "recoveryText"
        Layout.fillWidth: true
        role: NexusLabel.Role.Secondary
        text: {
            if (!root.updates.recoverySupported)
                return [qsTr("Snapshots are not available, so a failed update cannot be undone automatically. Keep a backup of important files."), root.unsupportedReason].filter(text => text.length > 0).join(" ");
            const newest = root.updates.newestSnapshot;
            return [qsTr("A snapshot keeps the system as it is, so you can go back to it. Your personal files are not touched."), newest > 0 ? qsTr("The newest one was created %1.").arg(Phrases.ago(newest, root.now)) : qsTr("There is none yet.")].join(" ");
        }
    }

    SwitchRow {
        Layout.fillWidth: true
        visible: root.updates.recoverySupported
        text: qsTr("Create a snapshot first")
        description: qsTr("Before updates are installed. One from the last 10 minutes is used again.")
        switchName: "snapshotSwitch"
        checked: root.options.snapshotFirst
        onToggled: checked => root.options.snapshotFirst = checked
    }

    NexusButton {
        objectName: "openRecovery"
        visible: root.canOpenRecovery && root.updates.recoverySupported
        symbol: "view-restore-symbolic"
        text: qsTr("Open recovery")
        onClicked: root.openRequested()
    }
}
