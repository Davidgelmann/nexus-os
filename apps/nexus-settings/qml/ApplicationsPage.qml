pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    property string error

    function refresh(): void {
        // Again on each visit, because applications come and go.
        if (visible)
            applications.load();
    }

    objectName: "applicationsPage"
    title: qsTr("Applications")
    onVisibleChanged: refresh()
    Component.onCompleted: refresh()

    DefaultApplications {
        id: applications

        onFailed: message => root.error = message
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.error
        onDismissed: root.error = ""
    }

    ConnectCard {
        title: qsTr("Default applications")
        description: qsTr("They open links and files unless you choose another one.")

        Repeater {
            model: KeyedListModel {
                key: "id"
                rows: applications.roles
            }

            RowLayout {
                id: role

                required property var entry

                Layout.fillWidth: true
                spacing: 12

                Item {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32

                    Image {
                        anchors.fill: parent
                        source: role.entry.icon.length > 0 ? "image://icon/" + encodeURIComponent(role.entry.icon) : ""
                        sourceSize: Qt.size(64, 64)
                        Accessible.ignored: true
                    }

                    NexusSymbol {
                        anchors.centerIn: parent
                        visible: role.entry.icon.length === 0
                        size: 22
                        name: role.entry.symbol
                        color: Theme.colors.textSecondary
                    }
                }

                SettingRow {
                    Layout.fillWidth: true
                    text: role.entry.label
                    description: role.entry.options.length === 0 ? qsTr("No application for this is installed") : ""

                    NexusSelect {
                        objectName: "default-" + role.entry.id
                        Layout.fillWidth: true
                        visible: role.entry.options.length > 0
                        accessibleName: role.entry.label
                        options: role.entry.current.length > 0 ? role.entry.options : [
                            {
                                value: "",
                                label: qsTr("Not chosen")
                            },
                            ...role.entry.options]
                        currentValue: role.entry.current
                        onSelected: value => {
                            if (value.length > 0 && value !== role.entry.current)
                                applications.setDefault(role.entry.id, value);
                        }
                    }
                }
            }
        }
    }
}
