import QtQuick
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

OverlayWindow {
    id: root

    readonly property ThemeSync themeSync: ThemeSync {}
    readonly property LauncherShortcut shortcut: LauncherShortcut {
        onActivated: root.toggle()
    }

    function show(): void {
        if (root.open)
            return;
        card.reset();
        root.open = true;
        AppCatalog.refresh();
    }

    function hide(): void {
        root.open = false;
    }

    function toggle(): void {
        if (root.open)
            root.hide();
        else
            root.show();
    }

    // A program can fail after the launcher has closed, so it comes back.
    function showFailure(message: string): void {
        root.show();
        card.showFailure(message);
    }

    scope: "nexus-launcher"
    LayerShell.Window.wantsToBeOnActiveScreen: true
    title: qsTr("Launcher")

    // KWin closes the window for Alt+F4 and when its screen goes away. Without
    // this `open` stays true and the next press of Meta does nothing.
    onClosing: close => {
        close.accepted = false;
        root.hide();
    }
    onOpenChanged: ComponentService.status = {
        open: root.open
    }
    onVisibleChanged: {
        if (!root.visible)
            card.finish();
    }
    Component.onCompleted: ComponentService.status = {
        open: false
    }

    Connections {
        target: ComponentService

        function onToggleRequested(view: string): void {
            root.toggle();
        }

        function onShowRequested(view: string): void {
            root.show();
        }

        function onHideRequested(): void {
            root.hide();
        }
    }

    Connections {
        target: AppLauncher

        function onFailed(message: string): void {
            root.showFailure(message);
        }
    }

    Connections {
        target: LauncherActions

        function onFailed(message: string): void {
            root.showFailure(message);
        }
    }

    LauncherCard {
        id: card

        anchors.centerIn: parent
        width: Math.min(760, parent.width - 2 * Theme.spaceMd)
        height: Math.min(560, parent.height - 2 * Theme.spaceMd)
        focus: true
        open: root.open
        progress: root.progress
        onCloseRequested: root.hide()
    }
}
