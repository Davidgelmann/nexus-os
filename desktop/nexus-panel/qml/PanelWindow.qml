pragma ComponentBehavior: Bound

import QtQuick
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

// The bar on one screen. The window is taller than the bar, because tooltips
// are drawn below it. Clicks there go to the windows behind.
Window {
    id: root

    required property PanelPopups popups

    readonly property RemoteComponent launcher: RemoteComponent {
        component: "Launcher"
    }
    readonly property RemoteComponent notifications: RemoteComponent {
        component: "Notifications"
    }

    // Only the button on the popup's own screen shows that it is open.
    function owns(popup: PanelPopup): bool {
        return popup.open && popup.Screen.name === root.Screen.name;
    }

    width: Screen.width
    height: Metrics.reserved + 100
    visible: true
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus
    title: qsTr("Panel")

    LayerShell.Window.scope: "nexus-panel"
    LayerShell.Window.layer: LayerShell.Window.LayerTop
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: Metrics.reserved
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

    ShellSurface {
        x: Metrics.gap
        y: Metrics.gap
        width: parent.width - 2 * Metrics.gap
        height: Metrics.barHeight
        radius: height / 2
        input: true
    }

    // The buttons reach to the screen edge, where the mouse stops by itself.
    SurfaceRegion {
        width: parent.width
        height: Metrics.gap + Metrics.barHeight
        blur: false
        input: true
    }

    Item {
        id: bar

        width: parent.width
        height: Metrics.gap + Metrics.barHeight

        Accessible.role: Accessible.ToolBar
        Accessible.name: qsTr("Panel")

        Row {
            id: left

            height: parent.height

            PanelButton {
                id: launcherButton

                leftInset: Metrics.gap + Theme.spaceXs
                leftPadding: leftInset + Theme.spaceSm + 2
                text: qsTr("Launcher")
                tooltip: qsTr("Applications")
                onClicked: root.launcher.toggle("")

                contentItem: NexusMark {
                    hovered: launcherButton.hovered
                }
            }

            PanelButton {
                id: windowButton

                readonly property real available: bar.width - right.width - desktops.width - launcherButton.width - Theme.spaceLg

                visible: opacity > 0
                opacity: ActiveWindow.available ? 1 : 0
                text: ActiveWindow.name
                tooltip: ActiveWindow.title === ActiveWindow.name ? "" : ActiveWindow.title
                opened: root.owns(root.popups.windowMenu)
                Accessible.description: qsTr("Window menu")
                onClicked: root.popups.toggleBelow(root.popups.windowMenu, windowButton)

                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                    }
                }

                contentItem: NexusLabel {
                    id: windowName

                    width: Math.min(implicitWidth, 280, Math.max(0, windowButton.available))
                    text: windowButton.text
                    font.weight: Font.DemiBold
                    font.pixelSize: Theme.fontBody - 1
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    verticalAlignment: Text.AlignVCenter
                    Accessible.ignored: true

                    // The old name fades out before the new one appears.
                    Behavior on text {
                        SequentialAnimation {
                            NumberAnimation {
                                target: windowName
                                property: "opacity"
                                to: 0
                                duration: Theme.durationFast / 2
                            }
                            PropertyAction {}
                            NumberAnimation {
                                target: windowName
                                property: "opacity"
                                to: 1
                                duration: Theme.durationFast
                            }
                        }
                    }
                }
            }

            DesktopIndicator {
                id: desktops

                height: parent.height
            }
        }

        Row {
            id: right

            anchors.right: parent.right
            height: parent.height

            TrayArea {
                height: parent.height
                // Many icons must not cover the launcher and the window menu.
                maximumWidth: bar.width / 3
                popups: root.popups
            }

            SnapshotButton {
                onClicked: root.popups.toggleBelow(root.popups.quickSettings, statusButton)
            }

            StatusButton {
                id: statusButton

                opened: root.owns(root.popups.quickSettings)
                onClicked: root.popups.toggleBelow(root.popups.quickSettings, statusButton)
            }

            NotificationButton {
                notifications: root.notifications
            }

            PanelButton {
                id: clockButton

                rightInset: Metrics.gap + Theme.spaceXs
                rightPadding: rightInset + Theme.spaceSm + 2
                text: MinuteClock.time
                tooltip: MinuteClock.longDate
                opened: root.owns(root.popups.calendar)
                Accessible.name: qsTr("%1, %2").arg(MinuteClock.time).arg(MinuteClock.longDate)
                onClicked: root.popups.toggleBelow(root.popups.calendar, clockButton)

                contentItem: Row {
                    spacing: Theme.spaceSm

                    NexusLabel {
                        height: parent.height
                        text: MinuteClock.shortDate
                        role: NexusLabel.Role.Secondary
                        font.pixelSize: Theme.fontBody - 1
                        verticalAlignment: Text.AlignVCenter
                        Accessible.ignored: true
                    }

                    NexusLabel {
                        height: parent.height
                        text: MinuteClock.time
                        font.pixelSize: Theme.fontBody - 1
                        font.weight: Font.DemiBold
                        font.features: ({
                                "tnum": 1
                            })
                        verticalAlignment: Text.AlignVCenter
                        Accessible.ignored: true
                    }
                }
            }
        }
    }

    PanelTooltip {
        y: Metrics.reserved
    }
}
