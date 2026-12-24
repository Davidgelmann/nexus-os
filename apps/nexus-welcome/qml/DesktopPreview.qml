pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// Small drawing of a desktop in one colour mode. The system mode shows both,
// side by side. It uses the real palettes, so it always matches them.
Item {
    id: root

    property int mode: Theme.Mode.Light

    implicitWidth: 160
    implicitHeight: 100
    Accessible.ignored: true

    component Desktop: Rectangle {
        id: desktop

        required property ThemePalette tones
        readonly property real unit: width / 160

        width: root.width
        height: root.height
        radius: Theme.radiusMd
        gradient: Gradient {
            GradientStop {
                position: 0
                color: desktop.tones.wallpaperSecondary
            }
            GradientStop {
                position: 0.55
                color: desktop.tones.wallpaperBase
            }
            GradientStop {
                position: 1
                color: desktop.tones.wallpaperPrimary
            }
        }

        // Panel
        Rectangle {
            x: 6 * desktop.unit
            y: 5 * desktop.unit
            width: parent.width - 2 * x
            height: 7 * desktop.unit
            radius: height / 2
            color: Qt.alpha(desktop.tones.surface, 0.8)
        }

        // Window
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 20 * desktop.unit
            width: 100 * desktop.unit
            height: 54 * desktop.unit
            radius: 6 * desktop.unit
            color: desktop.tones.surface
            border.width: 1
            border.color: desktop.tones.border

            Rectangle {
                x: 5 * desktop.unit
                y: x
                width: 25 * desktop.unit
                height: parent.height - 2 * y
                radius: 3 * desktop.unit
                color: desktop.tones.surfaceHover

                Rectangle {
                    x: 3 * desktop.unit
                    y: x
                    width: parent.width - 2 * x
                    height: 7 * desktop.unit
                    radius: height / 2
                    color: desktop.tones.accent
                }
            }

            Column {
                x: 37 * desktop.unit
                y: 9 * desktop.unit
                spacing: 6 * desktop.unit

                Repeater {
                    model: [32, 54, 46, 50]

                    Rectangle {
                        required property int modelData
                        required property int index

                        width: modelData * desktop.unit
                        height: 4 * desktop.unit
                        radius: height / 2
                        color: index === 0 ? desktop.tones.textPrimary : desktop.tones.textSecondary
                        opacity: index === 0 ? 0.9 : 0.4
                    }
                }
            }
        }

        // Dock
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height - height - 5 * desktop.unit
            width: 62 * desktop.unit
            height: 14 * desktop.unit
            radius: 5 * desktop.unit
            color: Qt.alpha(desktop.tones.surface, 0.8)

            Row {
                anchors.centerIn: parent
                spacing: 4 * desktop.unit

                Repeater {
                    model: 5

                    Rectangle {
                        required property int index

                        width: 7 * desktop.unit
                        height: width
                        radius: 2 * desktop.unit
                        color: index === 0 ? desktop.tones.accent : desktop.tones.controlBorder
                        opacity: index === 0 ? 1 : 0.55
                    }
                }
            }
        }
    }

    Item {
        width: root.mode === Theme.Mode.System ? root.width / 2 : root.width
        height: root.height
        clip: root.mode === Theme.Mode.System

        Desktop {
            tones: root.mode === Theme.Mode.Dark ? Theme.darkPalette : Theme.lightPalette
        }
    }

    Item {
        x: root.width / 2
        width: root.width / 2
        height: root.height
        visible: root.mode === Theme.Mode.System
        clip: true

        Desktop {
            x: -parent.x
            tones: Theme.darkPalette
        }
    }
}
