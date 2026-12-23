import QtQuick
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

// Shows a level or state for a moment, near the bottom centre. It never takes
// input or the keyboard.
Window {
    id: root

    property bool open: false
    property real progress: open ? 1 : 0
    property real level: 0

    visible: open || progress > 0
    title: qsTr("On-screen display")
    width: 420
    height: 96
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowTransparentForInput

    LayerShell.Window.scope: "on-screen-display"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorBottom
    LayerShell.Window.margins.bottom: Theme.spaceLg
    LayerShell.Window.wantsToBeOnActiveScreen: true
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

    Behavior on progress {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }
    Behavior on level {
        // The first value of a new display is there at once.
        enabled: root.progress > 0

        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }

    Connections {
        target: Osd

        function onShown(): void {
            if (Osd.hasLevel)
                root.level = Osd.level / Osd.maximum;
            root.open = true;
            hideTimer.restart();
        }
    }

    Timer {
        id: hideTimer

        interval: 1500
        onTriggered: root.open = false
    }

    // An empty shape that takes input means that clicks pass everywhere.
    SurfaceRegion {
        blur: false
        input: true
    }

    ShellSurface {
        id: capsule

        anchors.horizontalCenter: parent.horizontalCenter
        y: (parent.height - height) / 2 + (1 - root.progress) * Theme.spaceMd
        width: Math.min(row.implicitWidth + 2 * Theme.spaceLg, root.width - 2 * Theme.spaceMd)
        height: 56
        radius: height / 2
        opacity: root.progress
        scale: 0.94 + 0.06 * root.progress

        Accessible.role: Accessible.AlertMessage
        Accessible.name: Osd.hasLevel ? qsTr("%1, %2 percent").arg(Osd.text).arg(Osd.level) : Osd.text

        Row {
            id: row

            anchors.verticalCenter: parent.verticalCenter
            x: Theme.spaceLg
            spacing: Theme.spaceMd

            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                visible: name !== ""
                name: Osd.glyph
                size: 24
            }

            NexusIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: Osd.glyph === "" && name !== ""
                name: Osd.iconName
                size: 24
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: !Osd.hasLevel && text !== ""
                width: Math.min(implicitWidth, 300)
                text: Osd.text
                color: Theme.colors.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Rectangle {
                id: track

                anchors.verticalCenter: parent.verticalCenter
                visible: Osd.hasLevel
                width: 200
                height: 8
                radius: 4
                color: Theme.colors.surfaceHover
                border.width: 1
                border.color: Theme.colors.border

                Rectangle {
                    width: root.level > 0 ? Math.max(parent.height, parent.width * root.level) : 0
                    height: parent.height
                    radius: parent.radius
                    color: Theme.colors.accent
                }

                // Where 100 percent is, if the level can go above it.
                Rectangle {
                    visible: Osd.maximum > 100
                    x: parent.width * 100 / Osd.maximum - width / 2
                    y: -3
                    width: 2
                    height: parent.height + 6
                    radius: 1
                    color: Theme.colors.controlBorder
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: Osd.hasLevel
                width: 40
                text: qsTr("%1%").arg(Math.round(root.level * Osd.maximum))
                horizontalAlignment: Text.AlignRight
                color: Theme.colors.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
                font.features: ({
                        "tnum": 1
                    })
                textFormat: Text.PlainText
            }
        }
    }
}
