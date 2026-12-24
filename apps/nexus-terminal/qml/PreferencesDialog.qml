import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

// Changes apply at once, so the terminal behind the dialog is the preview.
NexusDialog {
    id: root

    property var families: []

    title: qsTr("Preferences")
    confirmText: qsTr("Done")
    cancelText: ""
    preferredWidth: 520
    onOpened: families = TerminalSettings.monospaceFamilies()

    SettingRow {
        Layout.fillWidth: true
        text: qsTr("Font")
        description: qsTr("Fonts with equally wide characters")

        NexusSelect {
            objectName: "fontFamily"
            accessibleName: qsTr("Font")
            options: root.families.map(family => ({
                        value: family,
                        label: family
                    }))
            currentValue: TerminalSettings.fontFamily
            onSelected: value => TerminalSettings.fontFamily = value
        }
    }

    SettingRow {
        Layout.fillWidth: true
        text: qsTr("Font size")

        NexusSlider {
            objectName: "fontSize"
            accessibleName: qsTr("Font size")
            implicitWidth: 176
            from: TerminalSettings.minimumFontSize
            to: TerminalSettings.maximumFontSize
            stepSize: 1
            value: TerminalSettings.fontSize
            onMoved: TerminalSettings.fontSize = value
        }

        NexusLabel {
            Layout.preferredWidth: 36
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.NoWrap
            text: qsTr("%1 px").arg(TerminalSettings.fontSize)
        }
    }

    SettingRow {
        Layout.fillWidth: true
        text: qsTr("Cursor")

        SegmentedControl {
            objectName: "cursorShape"
            accessibleName: qsTr("Cursor")
            options: [
                {
                    value: TerminalSettings.Block,
                    label: qsTr("Block")
                },
                {
                    value: TerminalSettings.Underline,
                    label: qsTr("Line")
                },
                {
                    value: TerminalSettings.Bar,
                    label: qsTr("Bar")
                }
            ]
            currentValue: TerminalSettings.cursorShape
            onSelected: value => TerminalSettings.cursorShape = value
        }
    }

    SettingRow {
        Layout.fillWidth: true
        text: qsTr("Lines to keep")
        description: qsTr("Older output is forgotten, in each tab")

        NexusSelect {
            objectName: "scrollback"
            accessibleName: qsTr("Lines to keep")
            // Also shows a number that was written to the file by hand.
            options: [...new Set([1000, 5000, 10000, 50000, 100000, TerminalSettings.scrollbackLines])].sort((a, b) => a - b).map(lines => ({
                        value: lines,
                        label: Number(lines).toLocaleString(Qt.locale(), "f", 0)
                    }))
            currentValue: TerminalSettings.scrollbackLines
            onSelected: value => TerminalSettings.scrollbackLines = value
        }
    }
}
