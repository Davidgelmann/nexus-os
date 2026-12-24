import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Updates of one kind.
ColumnLayout {
    id: root

    required property string kind
    required property var packages
    property alias expanded: heading.expanded

    readonly property var words: {
        switch (kind) {
        case "security":
            return {
                "title": qsTr("Security updates"),
                "text": qsTr("Close known security holes. Install these soon."),
                "symbol": "security-high-symbolic"
            };
        case "bugfix":
            return {
                "title": qsTr("Bug fixes"),
                "text": qsTr("Correct problems in installed software."),
                "symbol": "configure-symbolic"
            };
        case "enhancement":
            return {
                "title": qsTr("Improvements"),
                "text": qsTr("Add or improve features."),
                "symbol": "games-achievements-symbolic"
            };
        case "blocked":
            return {
                "title": qsTr("Held back"),
                "text": qsTr("Not installed for now: another package must change first, the package is locked, or it is released in steps. This usually solves itself."),
                "symbol": "media-playback-pause-symbolic"
            };
        default:
            return {
                "title": qsTr("Other updates"),
                "text": qsTr("Newer versions of installed software."),
                "symbol": "package-symbolic"
            };
        }
    }

    spacing: 0

    ExpandButton {
        id: heading

        objectName: "group-" + root.kind
        Layout.fillWidth: true
        symbol: root.words.symbol
        symbolColor: root.kind === "security" ? Theme.colors.accent : Theme.colors.textSecondary
        text: qsTr("%1 (%2)").arg(root.words.title).arg(root.packages.length)
        subtitle: root.words.text
        onClicked: expanded = !expanded
    }

    PackageRows {
        Layout.fillWidth: true
        Layout.leftMargin: 34
        expanded: heading.expanded
        rows: root.packages.map(entry => ({
                    "name": entry.name,
                    "version": entry.version,
                    "note": entry.summary
                }))
    }
}
