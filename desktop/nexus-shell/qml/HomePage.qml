import QtQuick
import QtQuick.Layouts
import Nexus.UI

NexusPage {
    id: root

    property date now: new Date()

    // C-style locales include seconds in the short format; the clock omits them.
    readonly property string timeFormat: Qt.locale().timeFormat(Locale.ShortFormat).replace(":ss", "")

    // Checking every second keeps the clock right after suspend or a clock
    // change. The text only updates when the minute does.
    Timer {
        interval: 1000
        running: root.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            const current = new Date();
            if (Math.floor(current.getTime() / 60000) !== Math.floor(root.now.getTime() / 60000))
                root.now = current;
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.topMargin: root.contentMargin
        Layout.bottomMargin: root.contentMargin
        spacing: Theme.spaceXs

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Display
            font.pixelSize: root.width < 500 ? Theme.fontDisplay : 1.75 * Theme.fontDisplay
            text: root.now.toLocaleTimeString(Qt.locale(), root.timeFormat)
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontHeading
            text: root.now.toLocaleDateString(Qt.locale(), Locale.LongFormat)
        }
    }

    NexusCard {
        Layout.fillWidth: true

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Heading
            text: qsTr("This is an early prototype")
        }

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            lineHeight: 1.4
            text: qsTr("It runs as a normal window and shows the NEXUS theme and navigation. The dock, launcher, panel and notifications are not built yet.")
        }
    }
}
