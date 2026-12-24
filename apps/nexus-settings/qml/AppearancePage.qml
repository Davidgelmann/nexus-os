import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.ShellKit
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    property string error

    function chooseMode(mode: int): void {
        error = "";
        if (mode === ShellSettings.colorMode || !writer.setColorMode(mode) || mode === Theme.Mode.System)
            return;
        colorScheme.apply(mode === Theme.Mode.Dark);
    }

    function modeText(): string {
        if (!colorScheme.available)
            return qsTr("NEXUS changes at once. Other applications keep their colours, because Plasma's program for colour schemes is not installed.");
        if (ShellSettings.colorMode === Theme.Mode.System)
            return qsTr("NEXUS uses the colours that are set for other applications.");
        return qsTr("NEXUS and other applications use these colours. Some applications need a restart.");
    }

    objectName: "appearancePage"
    title: qsTr("Appearance")

    AppearanceWriter {
        id: writer

        onFailed: message => root.error = message
    }

    DesktopColorScheme {
        id: colorScheme

        onFailed: message => root.error = message
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.error
        onDismissed: root.error = ""
    }

    ConnectCard {
        title: qsTr("Colours")
        description: root.modeText()

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceMd
            uniformCellSizes: true

            Accessible.role: Accessible.Grouping
            Accessible.name: qsTr("Colours")

            ColorModeTile {
                objectName: "modeLight"
                Layout.fillWidth: true
                text: qsTr("Light")
                palettes: [Theme.lightPalette]
                current: ShellSettings.colorMode === Theme.Mode.Light
                onClicked: root.chooseMode(Theme.Mode.Light)
            }

            ColorModeTile {
                objectName: "modeDark"
                Layout.fillWidth: true
                text: qsTr("Dark")
                palettes: [Theme.darkPalette]
                current: ShellSettings.colorMode === Theme.Mode.Dark
                onClicked: root.chooseMode(Theme.Mode.Dark)
            }

            ColorModeTile {
                objectName: "modeSystem"
                Layout.fillWidth: true
                text: qsTr("System")
                palettes: [Theme.lightPalette, Theme.darkPalette]
                current: ShellSettings.colorMode === Theme.Mode.System
                onClicked: root.chooseMode(Theme.Mode.System)
            }
        }
    }

    ConnectCard {
        title: qsTr("Motion and glass")

        ToggleRow {
            switchName: "reducedMotion"
            text: qsTr("Reduce motion")
            description: qsTr("Things appear at once instead of moving and fading.")
            value: ShellSettings.reducedMotion
            onEdited: on => writer.setReducedMotion(on)
        }

        ToggleRow {
            switchName: "reducedTransparency"
            text: qsTr("Reduce transparency")
            description: qsTr("Solid surfaces instead of glass. Easier to read, and faster on older computers.")
            value: ShellSettings.reducedTransparency
            onEdited: on => writer.setReducedTransparency(on)
        }
    }
}
