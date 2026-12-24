pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI
import Nexus.Settings

// Saved connections with a menu, and with a button to use them if `canActivate`.
RowList {
    id: root

    // Identifiers of connections with a running request.
    property var busy: []
    property var connections: []
    property bool canActivate: false

    signal activated(var connection, bool active)
    signal optionsRequested(var connection, Item item)

    visible: connections.length > 0

    readonly property NetworkWords words: NetworkWords {}

    Repeater {
        model: KeyedListModel {
            key: "uuid"
            rows: root.connections
        }

        NexusListItem {
            id: row

            required property var entry
            readonly property bool waiting: root.busy.includes(entry.uuid)

            objectName: "connection:" + entry.name
            width: parent?.width ?? 0
            flat: true
            symbol: root.words.typeSymbol(entry.type)
            symbolColor: entry.active ? Theme.colors.accent : Theme.colors.textPrimary
            text: entry.name
            subtitle: {
                const parts = [root.words.typeName(entry.type)];
                if (waiting)
                    parts.push(qsTr("please wait…"));
                else if (entry.active)
                    parts.push(entry.device.length > 0 ? qsTr("connected on %1").arg(entry.device) : qsTr("connected"));
                else
                    parts.push(entry.autoconnect ? qsTr("connects automatically") : qsTr("not connected"));
                return parts.join(", ");
            }

            NexusButton {
                objectName: "activate"
                visible: root.canActivate
                enabled: !row.waiting
                text: row.entry.active ? qsTr("Disconnect") : qsTr("Connect")
                Accessible.name: text + " " + row.entry.name
                onClicked: root.activated(row.entry, !row.entry.active)
            }

            NexusIconButton {
                id: menuButton

                objectName: "connectionOptions"
                symbol: "view-more-symbolic"
                text: qsTr("Options for %1").arg(row.entry.name)
                onClicked: root.optionsRequested(row.entry, menuButton)
            }
        }
    }
}
