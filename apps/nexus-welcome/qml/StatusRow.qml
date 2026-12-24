import QtQuick
import QtQuick.Layouts
import Nexus.UI

// The state of something: symbol, what it is and what that means.
Rectangle {
    id: root

    property string symbol
    property string title
    property string text
    // Shows that everything is as it should be.
    property bool good: false
    property bool busy: false

    implicitHeight: layout.implicitHeight + 2 * Theme.spaceMd
    radius: Theme.radiusLg
    color: Qt.alpha(good ? Theme.colors.accentSubtle : Theme.colors.surfaceHover, 0.7)
    Accessible.role: Accessible.StaticText
    Accessible.name: title + ". " + text

    Behavior on color {
        ColorAnimation {
            duration: Theme.durationSlow
        }
    }

    RowLayout {
        id: layout

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.margins: Theme.spaceMd
        spacing: Theme.spaceMd

        NexusSymbol {
            name: root.symbol
            size: 28
            color: root.good ? Theme.colors.accent : Theme.colors.textSecondary
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            NexusLabel {
                Layout.fillWidth: true
                font.weight: Font.DemiBold
                text: root.title
                Accessible.ignored: true
            }

            NexusLabel {
                Layout.fillWidth: true
                visible: text.length > 0
                role: NexusLabel.Role.Secondary
                text: root.text
                Accessible.ignored: true
            }

            NexusProgressBar {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceXs
                visible: root.busy
                indeterminate: true
                accessibleName: root.title
            }
        }

        NexusSymbol {
            visible: root.good
            name: "checkmark-symbolic"
            size: 22
            color: Theme.colors.accent
        }
    }
}
