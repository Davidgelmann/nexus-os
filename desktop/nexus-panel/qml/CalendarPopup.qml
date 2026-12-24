pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// The date and a month. Arrow keys move by day and week, Page Up and Page Down
// by month, Home goes back to today.
PanelPopup {
    id: root

    readonly property int cell: 40

    scope: "nexus-panel-calendar"
    alignEnd: true
    accessibleName: qsTr("Calendar")
    initialFocus: grid
    onOpening: month.goToToday()

    CalendarMonth {
        id: month

        onMonthChanged: direction => {
            slide.from = direction * Theme.spaceLg;
            slide.restart();
        }
    }

    Connections {
        target: MinuteClock

        function onDayChanged(): void {
            month.updateToday();
        }
    }

    Item {
        width: column.width + 2 * Theme.spaceMd
        height: column.height + 2 * Theme.spaceMd

        Column {
            id: column

            x: Theme.spaceMd
            y: Theme.spaceMd
            width: 7 * root.cell
            spacing: Theme.spaceMd - 4

            Column {
                width: parent.width

                NexusLabel {
                    width: parent.width
                    leftPadding: Theme.spaceSm
                    topPadding: Theme.spaceXs
                    text: month.selectedWeekday
                    color: Theme.colors.accent
                    font.pixelSize: Theme.fontBody - 1
                    font.weight: Font.DemiBold
                }

                NexusLabel {
                    width: parent.width
                    leftPadding: Theme.spaceSm
                    role: NexusLabel.Role.Heading
                    text: month.selectedDate
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }
            }

            Item {
                width: parent.width
                height: 32

                NexusLabel {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Theme.spaceSm
                    width: parent.width - buttons.width - x
                    text: month.title
                    role: NexusLabel.Role.Secondary
                    font.weight: Font.DemiBold
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }

                Row {
                    id: buttons

                    anchors.right: parent.right
                    spacing: Theme.spaceXs

                    T.AbstractButton {
                        id: todayButton

                        implicitWidth: implicitContentWidth + 2 * Theme.spaceSm + 8
                        implicitHeight: 32
                        text: qsTr("Today")
                        // Keeps its place, so the arrows do not move.
                        enabled: !month.todaySelected
                        opacity: enabled ? 1 : 0
                        focusPolicy: Qt.StrongFocus
                        hoverEnabled: true
                        Accessible.role: Accessible.Button
                        Accessible.name: text
                        Accessible.onPressAction: click()
                        Keys.onReturnPressed: click()
                        Keys.onEnterPressed: click()
                        onClicked: {
                            month.goToToday();
                            grid.forceActiveFocus(focusReason);
                        }

                        Behavior on opacity {
                            NumberAnimation {
                                duration: Theme.durationFast
                            }
                        }

                        background: Rectangle {
                            radius: height / 2
                            color: Qt.alpha(Theme.colors.accent, todayButton.down ? 0.28 : todayButton.hovered ? 0.2 : 0.12)

                            FocusRing {
                                radius: height / 2
                                shown: todayButton.visualFocus
                            }
                        }
                        contentItem: NexusLabel {
                            text: todayButton.text
                            color: Theme.colors.accent
                            font.pixelSize: Theme.fontCaption
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            Accessible.ignored: true
                        }
                    }

                    IconButton {
                        implicitWidth: 32
                        implicitHeight: 32
                        glyph: "chevron-left"
                        text: qsTr("Previous month")
                        onClicked: month.moveMonths(-1)
                    }

                    IconButton {
                        implicitWidth: 32
                        implicitHeight: 32
                        glyph: "chevron-right"
                        text: qsTr("Next month")
                        onClicked: month.moveMonths(1)
                    }
                }
            }

            Item {
                width: parent.width
                height: weekdays.height + grid.height

                Row {
                    id: weekdays

                    height: 24

                    Repeater {
                        model: month.weekdays

                        NexusLabel {
                            required property string modelData

                            width: root.cell
                            text: modelData
                            role: NexusLabel.Role.Secondary
                            font.pixelSize: Theme.fontCaption
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                    }
                }

                T.Control {
                    id: grid

                    implicitWidth: implicitContentWidth
                    implicitHeight: implicitContentHeight

                    y: weekdays.height
                    focusPolicy: Qt.StrongFocus
                    transform: Translate {
                        id: shift
                    }

                    Accessible.role: Accessible.Table
                    Accessible.name: qsTr("%1, selected %2").arg(month.title).arg(month.selectedName)
                    Accessible.focusable: true
                    Accessible.focused: activeFocus

                    Keys.onPressed: event => {
                        const days = {
                            [Qt.Key_Left]: LayoutMirroring.enabled ? 1 : -1,
                            [Qt.Key_Right]: LayoutMirroring.enabled ? -1 : 1,
                            [Qt.Key_Up]: -7,
                            [Qt.Key_Down]: 7
                        };
                        if (days[event.key])
                            month.moveDays(days[event.key]);
                        else if (event.key === Qt.Key_PageUp)
                            month.moveMonths(-1);
                        else if (event.key === Qt.Key_PageDown)
                            month.moveMonths(1);
                        else if (event.key === Qt.Key_Home)
                            month.goToToday();
                        else
                            return;
                        event.accepted = true;
                        // Shows the focus ring.
                        focusReason = Qt.TabFocusReason;
                    }

                    ParallelAnimation {
                        id: slide

                        property real from: 0

                        NumberAnimation {
                            target: shift
                            property: "x"
                            from: slide.from
                            to: 0
                            duration: Theme.durationNormal
                            easing.type: Easing.OutCubic
                        }
                        NumberAnimation {
                            target: grid
                            property: "opacity"
                            from: 0.2
                            to: 1
                            duration: Theme.durationNormal
                        }
                    }

                    contentItem: Grid {
                        columns: 7

                        Repeater {
                            model: month

                            Item {
                                id: dayCell

                                required property int index
                                required property string day
                                required property string name
                                required property bool inMonth
                                required property bool today
                                required property bool selected

                                width: root.cell
                                height: 36

                                Accessible.role: Accessible.Cell
                                Accessible.name: name
                                Accessible.selected: selected
                                Accessible.onPressAction: month.select(index)

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 32
                                    height: 32
                                    radius: 16
                                    color: dayCell.today ? Theme.colors.accent : dayCell.selected ? Qt.alpha(Theme.colors.accent, 0.18) : Qt.alpha(Theme.colors.textPrimary, hover.hovered ? 0.08 : 0)

                                    Behavior on color {
                                        ColorAnimation {
                                            duration: Theme.durationFast
                                        }
                                    }

                                    FocusRing {
                                        radius: height / 2
                                        shown: dayCell.selected && grid.visualFocus
                                    }
                                }

                                NexusLabel {
                                    anchors.centerIn: parent
                                    text: dayCell.day
                                    color: dayCell.today ? Theme.colors.onAccent : dayCell.selected ? Theme.colors.accent : Theme.colors.textPrimary
                                    opacity: dayCell.inMonth || dayCell.today ? 1 : 0.4
                                    font.pixelSize: Theme.fontBody - 1
                                    font.weight: dayCell.today || dayCell.selected ? Font.DemiBold : Font.Normal
                                    wrapMode: Text.NoWrap
                                    Accessible.ignored: true
                                }

                                HoverHandler {
                                    id: hover
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        grid.forceActiveFocus(Qt.MouseFocusReason);
                                        grid.focusReason = Qt.MouseFocusReason;
                                        month.select(dayCell.index);
                                    }
                                }
                            }
                        }
                    }

                    WheelHandler {
                        property real pending: 0

                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: event => {
                            pending += event.angleDelta.y;
                            const steps = Math.trunc(pending / 120);
                            if (steps !== 0) {
                                pending -= steps * 120;
                                month.moveMonths(-steps);
                            }
                        }
                    }
                }
            }
        }
    }
}
