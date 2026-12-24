import QtQuick
import QtQuick.Layouts
import Nexus.UI

// One run of APT, with the packages it changed.
FocusScope {
    id: root

    required property string time
    required property string command
    required property string error
    required property bool completed
    required property var counts
    required property var changes
    property bool expanded: false

    readonly property bool failed: error.length > 0 || !completed

    signal toggled

    function takeFocus(): void {
        header.forceActiveFocus(Qt.TabFocusReason);
    }

    // Who started it, as far as the command line tells.
    readonly property string source: {
        if (command.includes("packagekit"))
            return qsTr("Software update");
        if (command.includes("unattended-upgrade"))
            return qsTr("Automatic update");
        return command.length > 0 ? qsTr("Command: %1").arg(command) : qsTr("Package manager");
    }

    readonly property string summary: {
        const parts = [];
        if (counts.updated > 0)
            parts.push(qsTr("%1 updated").arg(counts.updated));
        if (counts.installed > 0)
            parts.push(qsTr("%1 installed").arg(counts.installed));
        if (counts.removed > 0)
            parts.push(qsTr("%1 removed").arg(counts.removed));
        if (counts.other > 0)
            parts.push(qsTr("%1 replaced").arg(counts.other));
        if (changes.length === 1 && parts.length === 1 && parts[0].startsWith("1 "))
            return qsTr("%1 %2").arg(changes[0].name).arg(words(changes[0].action));
        return parts.length > 0 ? parts.join(", ") : qsTr("No packages changed");
    }

    function words(action: string): string {
        return ({
                "installed": qsTr("installed"),
                "updated": qsTr("updated"),
                "removed": qsTr("removed"),
                "downgraded": qsTr("set to an older version"),
                "reinstalled": qsTr("installed again")
            })[action] ?? action;
    }

    function versions(change: var): string {
        if (change.oldVersion.length > 0 && change.newVersion.length > 0)
            return qsTr("%1 → %2").arg(change.oldVersion).arg(change.newVersion);
        return change.newVersion || change.oldVersion;
    }

    implicitHeight: column.implicitHeight + 2 * Theme.spaceSm

    GlassSurface {
        anchors.fill: parent
        radius: Theme.radiusLg
    }

    ColumnLayout {
        id: column

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spaceSm
        spacing: 0

        ExpandButton {
            id: header

            Layout.fillWidth: true
            focus: true
            expanded: root.expanded
            symbol: root.failed ? "mail-mark-important-symbolic" : root.counts.removed > 0 && root.counts.updated + root.counts.installed === 0 ? "edit-delete-symbolic" : root.counts.updated > 0 ? "system-software-update-symbolic" : "package-symbolic"
            symbolColor: root.failed ? Theme.colors.danger : Theme.colors.accent
            text: root.summary
            subtitle: [root.time, root.error.length > 0 ? qsTr("Ended with an error") : root.completed ? "" : qsTr("No end recorded"), root.source].filter(text => text.length > 0).join(" · ")
            onClicked: root.toggled()
        }

        PackageRows {
            Layout.fillWidth: true
            Layout.leftMargin: 34
            expanded: root.expanded
            rows: {
                if (!root.expanded && height === 0)
                    return [];
                const rows = root.changes.map(change => ({
                            "name": change.name,
                            "version": root.versions(change),
                            "note": root.changes.length > 1 && root.counts.updated !== root.changes.length ? root.words(change.action) : ""
                        }));
                if (root.error.length > 0)
                    rows.unshift({
                        "name": qsTr("Error"),
                        "version": "",
                        "note": root.error
                    });
                return rows;
            }
        }
    }
}
