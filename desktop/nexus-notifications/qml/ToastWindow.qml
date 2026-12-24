pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

// The stack of toasts at the top right. The window keeps one size and is
// transparent. Clicks beside a toast go to the window below.
Window {
    id: root

    readonly property int margin: Theme.spaceMd
    readonly property bool replying: replyingToast !== null
    property Toast replyingToast: null

    signal historyRequested

    // A list in a hidden window does not count its rows, so ask the model.
    readonly property int count: NotificationCenter.popups.count

    onCountChanged: {
        if (count === 0)
            leaving.restart();
    }

    // The compositor closes the window when its screen goes away. It opens again
    // on another one, because there can still be toasts.
    property bool closed: false
    onClosing: {
        closed = true;
        Qt.callLater(() => root.closed = false);
    }

    // The window stays until the last toast has faded out.
    visible: !closed && (count > 0 || leaving.running) && !NotificationCenter.historyOpen
    title: qsTr("Notifications")
    width: 380 + 2 * margin
    color: "transparent"
    flags: Qt.FramelessWindowHint

    // KWin treats a window with this scope as a notification.
    LayerShell.Window.scope: "notification"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorRight
    LayerShell.Window.wantsToBeOnActiveScreen: true
    // The keyboard stays with the user's window until a reply is written.
    LayerShell.Window.keyboardInteractivity: replying ? LayerShell.Window.KeyboardInteractivityOnDemand : LayerShell.Window.KeyboardInteractivityNone

    onVisibleChanged: {
        if (visible)
            NotificationCenter.window = root;
    }
    onHeightChanged: NotificationCenter.popupLimit = Math.max(1, Math.min(4, Math.floor(height / 150)))

    Timer {
        id: leaving

        interval: Theme.durationNormal * 2
    }

    Timer {
        running: root.visible
        interval: 30000
        repeat: true
        triggeredOnStart: true
        onTriggered: list.now = new Date()
    }

    HoverHandler {
        id: pointer
    }

    ListView {
        id: list

        property date now: new Date()

        x: root.margin
        y: root.margin - Theme.spaceXs
        width: parent.width - 2 * root.margin
        height: parent.height - y
        interactive: false
        spacing: Theme.spaceSm + 2
        // All toasts exist, so none loses its time or reply.
        cacheBuffer: 2000
        model: NotificationCenter.popups

        delegate: Toast {
            id: toast

            width: list.width
            now: list.now
            hold: pointer.hovered || root.replying
            crowded: NotificationCenter.waiting > 0
            onReplyingChanged: {
                if (replying)
                    root.replyingToast = toast;
                else if (root.replyingToast === toast)
                    root.replyingToast = null;
            }
        }

        add: Transition {
            NumberAnimation {
                property: "x"
                from: list.width + root.margin
                to: 0
                duration: Theme.durationNormal * 1.6
                easing.type: Easing.OutQuint
            }
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.durationNormal
            }
        }
        remove: Transition {
            NumberAnimation {
                property: "opacity"
                to: 0
                duration: Theme.durationNormal
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                property: "scale"
                to: 0.94
                duration: Theme.durationNormal
                easing.type: Easing.OutCubic
            }
        }
        displaced: Transition {
            NumberAnimation {
                property: "y"
                duration: Theme.durationNormal * 1.6
                easing.type: Easing.OutQuint
            }
            // Finishes an entrance that this movement interrupted.
            NumberAnimation {
                property: "x"
                to: 0
                duration: Theme.durationNormal
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                property: "opacity"
                to: 1
                duration: Theme.durationFast
            }
        }
    }

    T.AbstractButton {
        id: more

        readonly property bool shown: NotificationCenter.waiting > 0

        x: list.x + (list.width - width) / 2
        y: list.y + list.contentHeight + list.spacing
        width: moreLabel.implicitWidth + 2 * Theme.spaceMd
        height: 32
        visible: opacity > 0
        opacity: shown ? 1 : 0
        scale: pressed ? 0.96 : 1
        focusPolicy: Qt.NoFocus
        text: qsTr("%n more", "", NotificationCenter.waiting)
        onClicked: root.historyRequested()

        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: click()

        background: ShellSurface {
            radius: height / 2
            input: true
        }

        contentItem: Item {
            Text {
                id: moreLabel

                anchors.centerIn: parent
                text: more.text
                color: more.hovered ? Theme.colors.accent : Theme.colors.textPrimary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }
        Behavior on y {
            enabled: more.visible

            NumberAnimation {
                duration: Theme.durationNormal * 1.6
                easing.type: Easing.OutQuint
            }
        }
    }
}
