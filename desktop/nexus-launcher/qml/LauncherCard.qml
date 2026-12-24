pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.ShellKit

// The launcher itself: search at the top, below it the applications or the
// results, and the user at the bottom.
FocusScope {
    id: root

    property bool open: false
    property real progress: 1
    readonly property bool searching: field.text.trim() !== ""
    // Desktop file ID of the application that is starting.
    property string launching
    property string message
    property bool hasSystemSettings: false

    // Overshoots a little on the way in, which `progress` does not.
    property real settled: open ? 1 : 0

    signal closeRequested

    // Forgets what was typed and selected.
    function reset(): void {
        // It would close a launcher that was opened again meanwhile.
        closeTimer.stop();
        menu.close();
        field.clear();
        categories.select("");
        grid.reset();
        root.launching = "";
        root.message = "";
        root.hasSystemSettings = LauncherActions.hasSystemSettings();
        field.forceActiveFocus();
    }

    // Counts the start only now, so that nothing moves while the card closes.
    function finish(): void {
        const started = root.launching;
        root.reset();
        if (started !== "")
            AppCatalog.recordLaunch(started);
    }

    function showFailure(text: string): void {
        closeTimer.stop();
        root.launching = "";
        root.message = text;
    }

    function launch(app: string, action: string): void {
        if (app === "" || root.launching !== "")
            return;
        root.message = "";
        root.launching = app;
        const started = action === "" ? AppLauncher.launch(app) : AppLauncher.launchAction(app, action);
        if (started)
            closeTimer.restart();
        else if (root.message === "")
            root.showFailure(qsTr("%1 could not be started.").arg(AppCatalog.name(app)));
    }

    function activateResult(row: int): void {
        const result = search.get(row);
        switch (result.kind) {
        case SearchModel.Application:
            root.launch(result.target, "");
            break;
        case SearchModel.Calculation:
            LauncherActions.copyText(result.target);
            root.closeRequested();
            break;
        case SearchModel.Setting:
            LauncherActions.openSystemSettings(result.target);
            root.closeRequested();
            break;
        case SearchModel.WebSearch:
            AppLauncher.openUrl(LauncherActions.webSearchUrl(result.target));
            root.closeRequested();
            break;
        }
    }

    // Typing works wherever the focus is.
    function typeInField(event: KeyEvent): void {
        const command = event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier);
        if (field.activeFocus || command)
            return;
        if (event.key === Qt.Key_Backspace) {
            field.forceActiveFocus();
            field.remove(field.length - 1, field.length);
            event.accepted = true;
        } else if (event.text > " " && event.key !== Qt.Key_Delete) {
            field.forceActiveFocus();
            field.insert(field.length, event.text);
            event.accepted = true;
        }
    }

    opacity: progress
    scale: 0.92 + 0.08 * settled
    transform: Translate {
        y: (1 - root.progress) * Theme.spaceLg
    }

    Accessible.role: Accessible.Dialog
    Accessible.name: qsTr("Launcher")

    onSearchingChanged: field.forceActiveFocus()

    Keys.onPressed: event => root.typeInField(event)
    Keys.onEscapePressed: event => {
        event.accepted = field.text !== "";
        field.clear();
        field.forceActiveFocus();
    }

    Behavior on settled {
        NumberAnimation {
            duration: root.open ? 2 * Theme.durationNormal : Theme.durationNormal
            easing.type: root.open ? Easing.OutBack : Easing.OutCubic
            easing.overshoot: 1.4
        }
    }

    Timer {
        id: closeTimer

        // Long enough to see which application reacted.
        interval: Theme.durationNormal
        onTriggered: root.closeRequested()
    }

    AppListModel {
        id: allApps

        catalog: AppCatalog
        category: categories.current
    }

    AppListModel {
        id: mostUsedApps

        catalog: AppCatalog
        mostUsed: grid.columns
    }

    SearchModel {
        id: search

        catalog: AppCatalog
        query: field.text
    }

    ShellSurface {
        anchors.fill: parent
        radius: Theme.radiusLg + Theme.spaceSm

        // Clicks on the card do not reach the window, which would close.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.spaceMd
            spacing: Theme.spaceMd

            SearchField {
                id: field

                Layout.fillWidth: true
                focus: true

                Keys.onDownPressed: {
                    if (root.searching)
                        results.move(1);
                    else
                        grid.enter();
                }
                Keys.onUpPressed: {
                    if (root.searching)
                        results.move(-1);
                }
                Keys.onReturnPressed: results.activateCurrent()
                Keys.onEnterPressed: results.activateCurrent()
                Keys.onMenuPressed: results.openMenu()
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Item {
                    id: home

                    anchors.fill: parent
                    opacity: root.searching ? 0 : 1
                    visible: opacity > 0
                    enabled: !root.searching
                    transform: Translate {
                        y: (home.opacity - 1) * Theme.spaceMd
                    }

                    Behavior on opacity {
                        NumberAnimation {
                            duration: Theme.durationNormal
                            easing.type: Easing.OutCubic
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: Theme.spaceSm

                        CategoryBar {
                            id: categories

                            Layout.fillWidth: true
                            categories: AppCatalog.categories
                            onSelected: direction => grid.showChange(direction)

                            Keys.onUpPressed: field.forceActiveFocus()
                            Keys.onDownPressed: grid.enter()
                        }

                        AppGrid {
                            id: grid

                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            model: allApps
                            mostUsedModel: mostUsedApps
                            showMostUsed: categories.current === ""
                            progress: root.progress
                            launching: root.launching
                            menuOpen: menu.visible
                            onLaunched: app => root.launch(app, "")
                            onMenuRequested: (app, item, position) => menu.show(app, item, position)
                            onLeftAtTop: field.forceActiveFocus()
                        }
                    }
                }

                ResultList {
                    id: results

                    anchors.fill: parent
                    results: search
                    opacity: root.searching ? 1 : 0
                    visible: opacity > 0
                    enabled: root.searching
                    launching: root.launching
                    onActivated: row => root.activateResult(row)
                    onMenuRequested: (app, item, position) => menu.show(app, item, position)
                    transform: Translate {
                        y: (1 - results.opacity) * Theme.spaceMd
                    }

                    Behavior on opacity {
                        NumberAnimation {
                            duration: Theme.durationNormal
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            }

            MessageBar {
                Layout.fillWidth: true
                text: root.message
                onDismissed: {
                    root.message = "";
                    field.forceActiveFocus();
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceMd

                UserBadge {
                    Layout.fillWidth: true
                }

                QuietButton {
                    objectName: "systemSettings"
                    visible: root.hasSystemSettings
                    text: qsTr("System settings")
                    onClicked: {
                        LauncherActions.openSystemSettings();
                        root.closeRequested();
                    }
                }
            }
        }
    }

    AppMenu {
        id: menu

        objectName: "appMenu"

        onLaunched: (app, action) => root.launch(app, action)
    }
}
