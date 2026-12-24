pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.ShellKit

// The menu of a right click on the desktop.
OverlayWindow {
    id: root

    // What went wrong with the last picture, shown above the entries.
    property string problem

    property real clickX: 0
    property real clickY: 0

    signal chooseRequested

    // The entries, without the ones whose application is not installed.
    readonly property list<var> entries: [
        {
            text: qsTr("Change background…"),
            action: () => root.chooseRequested()
        },
        {
            text: qsTr("Use the NEXUS wallpaper"),
            hidden: ShellSettings.backgroundPicture.toString() === "",
            action: () => ShellSettings.backgroundPicture = ""
        },
        root.settingsEntry(qsTr("Display settings"), "display", ["kcm_kscreen"]), root.settingsEntry(qsTr("Settings"), "", ["kcm_landingpage", "systemsettings"])].filter(entry => !entry.hidden)

    // Opens the NEXUS settings, at `page` if that is not empty. Without them,
    // the first of `alternatives` that is installed.
    function settingsEntry(text: string, page: string, alternatives: list<string>): var {
        const nexusSettings = "io.github.davidgelmann.NexusSettings";
        const application = ApplicationLookup.firstInstalled([nexusSettings, ...alternatives]);
        return {
            text: text,
            hidden: application === "",
            group: "settings",
            action: () => {
                if (application === nexusSettings && page !== "")
                    AppLauncher.launchAction(application, page);
                else
                    AppLauncher.launch(application);
            }
        };
    }

    // Shows the menu with a corner at this position of the current screen.
    function openAt(x: real, y: real): void {
        clickX = x;
        clickY = y;
        open = true;
        // Each time the keyboard starts at the top.
        for (let i = 0; i < repeater.count; ++i)
            buttonAt(i).focus = false;
        menu.forceActiveFocus();
    }

    function openCentered(): void {
        openAt((Screen.width - card.width) / 2, (Screen.height - card.height) / 2);
    }

    function buttonAt(index: int): MenuEntry {
        return (repeater.itemAt(index) as Line).button;
    }

    // Moves the focus `offset` lines and wraps around.
    function moveFocus(offset: int): void {
        let index = offset > 0 ? -1 : 0;
        for (let i = 0; i < repeater.count; ++i) {
            if (buttonAt(i).activeFocus)
                index = i;
        }
        const count = repeater.count;
        buttonAt((index + offset + count) % count).forceActiveFocus(Qt.TabFocusReason);
    }

    // One entry, with a line above the first one of each group.
    component Line: ColumnLayout {
        id: line

        required property var modelData
        required property int index
        readonly property alias button: entry

        Layout.fillWidth: true
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.margins: Theme.spaceXs
            Layout.leftMargin: Theme.spaceMd
            Layout.rightMargin: Theme.spaceMd
            implicitHeight: 1
            visible: line.index > 0 && line.modelData.group !== root.entries[line.index - 1]?.group
            color: Theme.colors.border
        }

        MenuEntry {
            id: entry

            Layout.fillWidth: true
            text: line.modelData.text
            onClicked: {
                // The action may change the entries and with them this one.
                const action = line.modelData.action;
                root.dismiss();
                action();
            }
        }
    }

    scope: "nexus-desktop-menu"
    title: qsTr("Desktop menu")
    onDismissed: problem = ""
    // KWin closes the window for Alt+F4 and when its screen goes away. Without
    // this `open` stays true and the menu never comes back.
    onClosing: close => {
        close.accepted = false;
        root.dismiss();
    }

    ShellSurface {
        id: card

        // The menu opens to the other side when it would leave the screen.
        readonly property bool flipX: root.clickX + width + Theme.spaceMd > root.width
        readonly property bool flipY: root.clickY + height + Theme.spaceMd > root.height

        // The screen can be smaller than at the click when a message is shown.
        x: Math.max(Theme.spaceSm, Math.min(root.width - width - Theme.spaceSm, flipX ? root.clickX - width : root.clickX))
        y: Math.max(Theme.spaceSm, Math.min(root.height - height - Theme.spaceSm, flipY ? root.clickY - height : root.clickY))
        width: Math.max(220, Math.min(320, column.implicitWidth + 2 * Theme.spaceSm))
        height: column.implicitHeight + 2 * Theme.spaceSm
        opacity: root.progress
        scale: 0.94 + 0.06 * root.progress
        transformOrigin: flipX ? (flipY ? Item.BottomRight : Item.TopRight) : (flipY ? Item.BottomLeft : Item.TopLeft)

        // A click between the entries must not close the menu.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        FocusScope {
            id: menu

            anchors.fill: parent
            anchors.margins: Theme.spaceSm
            focus: true
            Accessible.role: Accessible.PopupMenu
            Accessible.name: root.title

            Keys.onDownPressed: root.moveFocus(1)
            Keys.onUpPressed: root.moveFocus(-1)
            Keys.onTabPressed: root.moveFocus(1)
            Keys.onBacktabPressed: root.moveFocus(-1)

            ColumnLayout {
                id: column

                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                NexusLabel {
                    Layout.fillWidth: true
                    Layout.margins: Theme.spaceSm
                    Layout.leftMargin: Theme.spaceMd
                    Layout.rightMargin: Theme.spaceMd
                    // The text wraps, so it does not decide the width.
                    Layout.preferredWidth: 0
                    visible: text !== ""
                    text: root.problem
                    role: NexusLabel.Role.Secondary
                    Accessible.role: Accessible.AlertMessage
                }

                Repeater {
                    id: repeater

                    model: root.entries

                    Line {}
                }
            }
        }
    }
}
