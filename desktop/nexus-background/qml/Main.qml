pragma ComponentBehavior: Bound

import QtQuick
import Nexus.ShellKit

// One background window for each screen, and one menu for all of them. This is
// not an Item, because a window inside an Item without a window stays hidden.
QtObject {
    id: root

    readonly property ThemeSync themeSync: ThemeSync {}
    // The file that the user picked last. A problem with another one, such as a
    // file that was deleted later, is not reported.
    property string chosenPicture

    // Keeps the windows of the other screens when one is added or removed.
    // A list of screens as the model would create all of them again.
    function updateScreens(): void {
        const names = Application.screens.map(screen => screen.name);
        for (let i = screenNames.count - 1; i >= 0; --i) {
            if (!names.includes(screenNames.get(i).name))
                screenNames.remove(i);
        }
        for (const name of names) {
            let known = false;
            for (let i = 0; i < screenNames.count; ++i)
                known = known || screenNames.get(i).name === name;
            if (!known)
                screenNames.append({
                    name: name
                });
        }
    }

    function showProblem(message: string): void {
        menu.problem = message;
        if (menu.clickX > 0 || menu.clickY > 0)
            menu.openAt(menu.clickX, menu.clickY);
        else
            menu.openCentered();
    }

    Component.onCompleted: updateScreens()

    readonly property list<QtObject> parts: [
        Connections {
            target: Application

            function onScreensChanged(): void {
                root.updateScreens();
            }
        },
        ListModel {
            id: screenNames
        },
        Instantiator {
            model: screenNames

            BackgroundWindow {
                id: window

                required property string name

                readonly property var info: Application.screens.find(candidate => candidate.name === name)

                screen: info ?? null
                // Qt moves a window to the screen that contains its geometry.
                x: info?.virtualX ?? 0
                y: info?.virtualY ?? 0
                width: info?.width ?? 1
                height: info?.height ?? 1
                onMenuRequested: (x, y) => {
                    menu.screen = window.info;
                    menu.x = window.info.virtualX;
                    menu.y = window.info.virtualY;
                    menu.width = window.info.width;
                    menu.height = window.info.height;
                    menu.openAt(x, y);
                }
                onPictureFailed: {
                    if (root.chosenPicture !== "" && root.chosenPicture === ShellSettings.backgroundPicture.toString()) {
                        root.chosenPicture = "";
                        root.showProblem(qsTr("This picture cannot be shown. The file may be damaged."));
                    }
                }
            }
        },
        DesktopMenu {
            id: menu

            onChooseRequested: chooser.open(qsTr("Choose a background picture"))
        },
        PictureChooser {
            id: chooser

            onChosen: picture => {
                root.chosenPicture = picture.toString();
                ShellSettings.backgroundPicture = picture;
                if (ShellSettings.backgroundPicture.toString() !== root.chosenPicture)
                    root.showProblem(qsTr("This file cannot be read."));
            }
            onFailed: message => root.showProblem(message)
        },
        // A way to the menu without a mouse, for a shortcut or another component.
        Connections {
            target: ComponentService

            function onShowRequested(view: string): void {
                if (view === "menu")
                    menu.openCentered();
            }

            function onToggleRequested(view: string): void {
                if (view === "menu" && !menu.open)
                    menu.openCentered();
                else
                    menu.dismiss();
            }

            function onHideRequested(): void {
                menu.dismiss();
            }
        },
        Connections {
            target: AppLauncher

            function onFailed(message: string): void {
                root.showProblem(message);
            }
        }
    ]
}
