pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import Nexus.UI
import Nexus.ShellKit

// One dock for each screen. They share the model, so they show the same.
QtObject {
    id: root

    signal peekRequested(string view)

    readonly property ThemeSync themeSync: ThemeSync {}

    readonly property DockModel dockModel: DockModel {
        pinnedApps: ShellSettings.pinnedApps
        leaveDuration: Theme.durationNormal
        onPinnedAppsEdited: apps => ShellSettings.pinnedApps = apps
        onApplicationActionRequested: (desktopId, action) => AppLauncher.launchAction(desktopId, action)
    }

    readonly property RemoteComponent launcher: RemoteComponent {
        component: "Launcher"
    }

    readonly property DockShortcuts shortcuts: DockShortcuts {
        onActivated: slot => root.dockModel.activate(root.dockModel.keyAt(slot))
    }

    readonly property Connections requests: Connections {
        target: ComponentService

        function onShowRequested(view: string): void {
            root.peekRequested(view);
        }

        function onToggleRequested(view: string): void {
            root.peekRequested(view);
        }
    }

    readonly property Instantiator docks: Instantiator {
        model: Application.screens

        DockWindow {
            id: dock

            required property var modelData

            output: modelData
            dockModel: root.dockModel
            launcher: root.launcher

            readonly property Connections peeks: Connections {
                target: root

                function onPeekRequested(): void {
                    dock.peek();
                }
            }
        }
    }
}
