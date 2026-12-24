import QtQuick
import Nexus.ShellKit

// The notification service of the desktop: toasts, the history and the
// on-screen display. Other components open the history with the view "history"
// or an empty one.
QtObject {
    id: root

    readonly property ThemeSync themeSync: ThemeSync {}

    function handles(view: string): bool {
        return view === "" || view === "history";
    }

    Component.onCompleted: Osd.registerOnBus()

    // Windows inside an Item would wait until that is in a window itself.
    readonly property list<QtObject> parts: [
        Binding {
            target: NotificationCenter
            property: "doNotDisturb"
            value: ShellSettings.doNotDisturb
        },
        Binding {
            target: ComponentService
            property: "status"
            value: ({
                    "unread": NotificationCenter.unread,
                    "doNotDisturb": ShellSettings.doNotDisturb,
                    "serverActive": NotificationCenter.serverActive
                })
        },
        Connections {
            target: NotificationCenter

            function onDoNotDisturbEnded(): void {
                ShellSettings.doNotDisturb = false;
            }
        },
        Connections {
            target: ComponentService

            function onToggleRequested(view: string): void {
                if (root.handles(view))
                    history.open = !history.open;
            }

            function onShowRequested(view: string): void {
                if (root.handles(view))
                    history.open = true;
            }

            function onHideRequested(): void {
                history.open = false;
            }
        },
        GlobalShortcut {
            name: "toggle-notification-history"
            text: qsTr("Show or hide the notification history")
            sequence: "Meta+N"
            onActivated: history.open = !history.open
        },
        HistoryWindow {
            id: history
        },
        ToastWindow {
            onHistoryRequested: history.open = true
        },
        OsdWindow {}
    ]
}
