pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import org.kde.layershell as LayerShell
import Nexus.UI
import Nexus.ShellKit

// Everything that arrived and was not cleared, grouped by application.
OverlayWindow {
    id: root

    // A list in a hidden window does not count its rows, so ask the model.
    readonly property bool empty: NotificationCenter.history.count === 0

    function quietSummary(): string {
        if (!NotificationCenter.serverActive)
            return qsTr("Not available");
        if (NotificationCenter.doNotDisturb) {
            const end = NotificationCenter.quietEnd;
            return isNaN(end.getTime()) ? qsTr("Only important notifications appear") : qsTr("Until %1").arg(end.toLocaleTimeString(Qt.locale(), Locale.ShortFormat));
        }
        const applications = NotificationCenter.silencedBy;
        return applications.length > 0 ? qsTr("Silenced by %1").arg(applications.join(", ")) : qsTr("Notifications appear on the desktop");
    }

    title: qsTr("Notification history")
    scope: "nexus-notification-history"

    // Leaves the panel free, so its button can close the history again.
    LayerShell.Window.exclusionZone: 0
    LayerShell.Window.wantsToBeOnActiveScreen: true

    onOpenChanged: {
        NotificationCenter.historyOpen = open;
        if (!open)
            return;
        NotificationCenter.window = root;
        list.currentIndex = 0;
        list.positionViewAtBeginning();
        if (empty)
            quietSwitch.forceActiveFocus(Qt.OtherFocusReason);
        else
            list.focusCurrent();
    }

    Timer {
        running: root.visible
        interval: 30000
        repeat: true
        triggeredOnStart: true
        onTriggered: list.now = new Date()
    }

    ShellSurface {
        id: card

        readonly property int pad: Theme.spaceMd
        readonly property real available: parent.height - 2 * y
        readonly property real wanted: header.height + 3 * pad + Math.max(list.contentHeight, root.empty ? 180 : 0)

        x: parent.width - width - Theme.spaceMd + (1 - root.progress) * Theme.spaceXl
        y: Theme.spaceMd - Theme.spaceXs
        width: Math.min(420, parent.width - 2 * Theme.spaceMd)
        height: Math.min(wanted, available)
        radius: Theme.radiusLg + 4
        opacity: root.progress

        Accessible.role: Accessible.Dialog
        Accessible.name: root.title

        Behavior on height {
            enabled: root.progress === 1

            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.OutCubic
            }
        }

        // Clicks on the card do not close it.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        ColumnLayout {
            id: header

            x: card.pad
            y: card.pad
            width: parent.width - 2 * card.pad
            spacing: Theme.spaceSm

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                spacing: Theme.spaceSm

                NexusLabel {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.spaceXs
                    role: NexusLabel.Role.Heading
                    text: qsTr("Notifications")
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                }

                ActionButton {
                    visible: !root.empty
                    text: qsTr("Clear all")
                    onClicked: {
                        NotificationCenter.history.closeAll();
                        quietSwitch.forceActiveFocus(Qt.OtherFocusReason);
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.spaceXs
                Layout.rightMargin: Theme.spaceXs
                spacing: Theme.spaceMd

                Glyph {
                    name: ShellSettings.doNotDisturb ? "bell-off" : "bell"
                    size: 24
                    color: ShellSettings.doNotDisturb ? Theme.colors.accent : Theme.colors.textSecondary
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    NexusLabel {
                        Layout.fillWidth: true
                        text: qsTr("Do not disturb")
                        Accessible.ignored: true
                    }

                    NexusLabel {
                        Layout.fillWidth: true
                        role: NexusLabel.Role.Secondary
                        text: root.quietSummary()
                        font.pixelSize: Theme.fontCaption
                    }
                }

                NexusSwitch {
                    id: quietSwitch

                    Accessible.name: qsTr("Do not disturb")
                    Accessible.description: root.quietSummary()
                    enabled: NotificationCenter.serverActive
                    checked: ShellSettings.doNotDisturb
                    onToggled: {
                        ShellSettings.doNotDisturb = checked;
                        checked = Qt.binding(() => ShellSettings.doNotDisturb);
                    }
                    Keys.onDownPressed: list.focusCurrent()
                }
            }

            Item {
                Layout.fillWidth: true
                implicitHeight: ShellSettings.doNotDisturb ? quietChoice.implicitHeight : 0
                visible: implicitHeight > 0
                clip: true

                Behavior on implicitHeight {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }

                SegmentedControl {
                    id: quietChoice

                    width: parent.width
                    accessibleName: qsTr("How long")
                    options: [
                        {
                            value: NotificationCenter.UntilTurnedOff,
                            label: qsTr("Until I turn it off")
                        },
                        {
                            value: NotificationCenter.ForOneHour,
                            label: qsTr("1 hour")
                        },
                        {
                            value: NotificationCenter.UntilMorning,
                            label: qsTr("Until 7:00")
                        }
                    ]
                    currentValue: NotificationCenter.quietMode
                    onSelected: value => {
                        NotificationCenter.quietMode = value;
                    }
                }
            }
        }

        ListView {
            id: list

            property date now: new Date()

            function focusCurrent(): void {
                if (count === 0)
                    return;
                currentIndex = Math.max(0, Math.min(currentIndex, count - 1));
                forceLayout();
                if (currentItem)
                    currentItem.forceActiveFocus(Qt.OtherFocusReason);
            }

            function move(step: int): void {
                const next = currentIndex + step;
                if (next < 0) {
                    quietSwitch.forceActiveFocus(Qt.TabFocusReason);
                } else if (next < count) {
                    currentIndex = next;
                    focusCurrent();
                }
            }

            // Room for the focus ring inside the clipped area. The height does
            // not follow the card, because the card follows the list.
            x: card.pad - 4
            y: header.y + header.height + card.pad - 4
            height: Math.max(0, card.available - y - card.pad + 4)
            width: parent.width - 2 * x
            leftMargin: 4
            rightMargin: 4
            topMargin: 4
            bottomMargin: 4
            clip: true
            spacing: Theme.spaceSm
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: Theme.durationNormal
            model: NotificationCenter.history
            activeFocusOnTab: true
            onActiveFocusChanged: {
                if (activeFocus && root.activeFocusItem === list)
                    focusCurrent();
            }
            Accessible.role: Accessible.List
            Accessible.name: root.title

            Keys.onDownPressed: move(1)
            Keys.onUpPressed: move(-1)

            // The row with the keyboard focus went away: the next one gets it.
            onCountChanged: {
                if (root.open && (!root.activeFocusItem || activeFocus))
                    Qt.callLater(focusCurrent);
            }

            delegate: HistoryEntry {
                width: ListView.view.width - 8
                now: list.now
                onUsed: root.dismiss()
            }

            add: Transition {
                NumberAnimation {
                    properties: "opacity"
                    from: 0
                    to: 1
                    duration: Theme.durationNormal
                }
                NumberAnimation {
                    properties: "scale"
                    from: 0.96
                    to: 1
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }
            remove: Transition {
                NumberAnimation {
                    property: "x"
                    to: list.width
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    property: "opacity"
                    to: 0
                    duration: Theme.durationNormal
                }
            }
            displaced: Transition {
                NumberAnimation {
                    property: "y"
                    duration: Theme.durationNormal * 1.4
                    easing.type: Easing.OutQuint
                }
                NumberAnimation {
                    properties: "opacity,scale"
                    to: 1
                    duration: Theme.durationFast
                }
            }

            T.ScrollBar.vertical: T.ScrollBar {
                id: scrollBar

                implicitWidth: 8
                padding: 2
                policy: list.contentHeight > list.height ? T.ScrollBar.AsNeeded : T.ScrollBar.AlwaysOff

                contentItem: Rectangle {
                    implicitWidth: 4
                    radius: 2
                    color: Theme.colors.controlBorder
                    opacity: scrollBar.active ? 0.8 : 0

                    Behavior on opacity {
                        NumberAnimation {
                            duration: Theme.durationNormal
                        }
                    }
                }
            }
        }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: header.bottom
            anchors.topMargin: Theme.spaceXl
            width: parent.width - 2 * Theme.spaceXl
            spacing: Theme.spaceSm
            visible: opacity > 0
            opacity: root.empty ? 1 : 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }

            Glyph {
                anchors.horizontalCenter: parent.horizontalCenter
                name: NotificationCenter.serverActive ? "bell" : "warning"
                size: 40
                color: Theme.colors.accent
            }

            NexusLabel {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.weight: Font.DemiBold
                text: NotificationCenter.serverActive ? qsTr("You are up to date") : qsTr("Notifications are not available")
            }

            NexusLabel {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                role: NexusLabel.Role.Secondary
                text: NotificationCenter.serverActive ? qsTr("New notifications will collect here.") : NotificationCenter.serverOwner !== "" ? qsTr("The program %1 shows them instead.").arg(NotificationCenter.serverOwner) : qsTr("The notification service could not start.")
            }
        }
    }
}
