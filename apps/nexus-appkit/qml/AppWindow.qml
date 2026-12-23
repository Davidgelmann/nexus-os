import QtQuick
import Nexus.UI
import Nexus.ShellKit

// Window of a NEXUS application: wallpaper for the glass, the user's appearance
// settings and the common shortcuts. Children fill the window's glass scene.
Window {
    id: root

    default property alias content: scene.content
    // A dialog or menu is open. Bind `enabled` of shortcuts to its opposite.
    readonly property alias modal: scene.modal
    readonly property ThemeSync themeSync: ThemeSync {}

    width: 1080
    height: 720
    minimumWidth: 400
    minimumHeight: 420
    visible: true
    color: Theme.colors.wallpaperBase

    Binding {
        target: Theme
        property: "reducedTransparency"
        value: ShellSettings.reducedTransparency
    }

    Shortcut {
        sequences: [StandardKey.Quit]
        onActivated: Qt.quit()
    }

    Connections {
        target: LaunchRequest

        function onActivated(): void {
            root.show();
            root.raise();
            root.requestActivate();
        }
    }

    GlassScene {
        id: scene

        anchors.fill: parent
    }
}
