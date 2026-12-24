import QtQuick
import QtQuick.Layouts
import Nexus.UI

// An application in a list.
Tile {
    id: root

    required property string key
    required property string name
    required property string summary
    required property string iconName
    required property string sources
    required property bool installed
    required property bool busy
    required property double fraction
    required property string released
    // Shows the date of the newest release instead of the sources.
    property bool showReleased: false

    signal opened(string key)

    objectName: "application-" + key
    implicitHeight: 100
    text: name + ", " + summary + (installed ? ", " + qsTr("installed") : "")
    onClicked: opened(key)

    RowLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 14

        AppIcon {
            size: 48
            name: root.iconName
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            NexusLabel {
                Layout.fillWidth: true
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
                text: root.name
            }

            NexusLabel {
                Layout.fillWidth: true
                visible: text.length > 0
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
                elide: Text.ElideRight
                wrapMode: Text.Wrap
                maximumLineCount: 2
                text: root.summary
            }

            NexusProgressBar {
                Layout.fillWidth: true
                Layout.topMargin: 6
                visible: root.busy
                indeterminate: root.fraction < 0
                value: Math.max(0, root.fraction)
                accessibleName: qsTr("Progress of %1").arg(root.name)
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                visible: !root.busy
                spacing: Theme.spaceXs

                NexusSymbol {
                    visible: root.installed
                    name: "checkmark-symbolic"
                    size: 14
                    color: Theme.colors.accent
                }

                NexusLabel {
                    Layout.fillWidth: true
                    font.pixelSize: Theme.fontCaption
                    color: root.installed ? Theme.colors.accent : Theme.colors.textSecondary
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                    text: root.installed ? qsTr("Installed") : root.showReleased ? root.released : root.sources
                }
            }
        }
    }
}
