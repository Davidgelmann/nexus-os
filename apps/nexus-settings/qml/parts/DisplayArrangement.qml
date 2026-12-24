pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Nexus.UI
import Nexus.Settings

// Plan of the desktop with all displays that are in use. A click selects one,
// dragging moves it. Alt with an arrow key does the same as dragging.
Item {
    id: root

    property var displays: []
    property int selectedId: -1

    signal selected(int id)
    signal moved(int id, int x, int y)

    readonly property var placed: displays.filter(display => display.placed)
    readonly property real desktopWidth: Math.max(1, ...placed.map(display => display.x + display.width))
    readonly property real desktopHeight: Math.max(1, ...placed.map(display => display.y + display.height))
    // Leaves room to drag a display to a new side.
    readonly property real factor: Math.min((width - 2 * Theme.spaceMd) / (desktopWidth * 1.25), (height - 2 * Theme.spaceMd) / (desktopHeight * 1.25), 0.14)
    readonly property real originX: (width - desktopWidth * factor) / 2
    readonly property real originY: (height - desktopHeight * factor) / 2

    implicitHeight: 220
    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Arrangement of the displays")

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusLg
        color: Qt.alpha(Theme.colors.background, 0.5)
        border.width: 1
        border.color: Theme.colors.border
    }

    Repeater {
        model: KeyedListModel {
            key: "id"
            rows: root.placed
        }

        T.AbstractButton {
            id: tile

            required property var entry
            readonly property bool current: entry.id === root.selectedId
            readonly property real wantedX: root.originX + entry.x * root.factor
            readonly property real wantedY: root.originY + entry.y * root.factor

            function nudge(horizontal: int, vertical: int): void {
                // Far enough to pass the neighbour.
                root.moved(entry.id, entry.x + horizontal * root.desktopWidth, entry.y + vertical * root.desktopHeight);
            }

            // The binding ends with a drag and has to come back after it.
            function settle(): void {
                x = Qt.binding(() => wantedX);
                y = Qt.binding(() => wantedY);
            }

            objectName: "display-" + entry.name
            x: wantedX
            y: wantedY
            z: drag.active ? 2 : current ? 1 : 0
            width: entry.width * root.factor
            height: entry.height * root.factor
            focusPolicy: Qt.StrongFocus
            onClicked: root.selected(entry.id)

            Accessible.role: Accessible.RadioButton
            Accessible.name: entry.label
            Accessible.checkable: true
            Accessible.checked: current
            Accessible.onPressAction: click()

            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            Keys.onPressed: event => {
                if (event.modifiers !== Qt.AltModifier)
                    return;
                const step = {
                    [Qt.Key_Left]: [-1, 0],
                    [Qt.Key_Right]: [1, 0],
                    [Qt.Key_Up]: [0, -1],
                    [Qt.Key_Down]: [0, 1]
                }[event.key];
                if (step) {
                    nudge(step[0], step[1]);
                    event.accepted = true;
                }
            }

            Behavior on x {
                enabled: !drag.active

                NumberAnimation {
                    duration: Theme.durationSlow
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Theme.easeGlide
                }
            }

            Behavior on y {
                enabled: !drag.active

                NumberAnimation {
                    duration: Theme.durationSlow
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Theme.easeGlide
                }
            }

            DragHandler {
                id: drag

                enabled: root.placed.length > 1
                onActiveChanged: {
                    if (active) {
                        root.selected(tile.entry.id);
                        return;
                    }
                    const x = (tile.x - root.originX) / root.factor;
                    const y = (tile.y - root.originY) / root.factor;
                    tile.settle();
                    root.moved(tile.entry.id, Math.round(x), Math.round(y));
                }
            }

            background: Rectangle {
                // The gap between neighbours.
                anchors.fill: parent
                anchors.margins: 2
                radius: Theme.radiusMd
                color: tile.current ? Theme.colors.accentSubtle : Qt.alpha(Theme.colors.surface, tile.hovered ? 1 : 0.85)
                border.width: tile.current ? 2 : 1
                border.color: tile.current ? Theme.colors.accent : Theme.colors.controlBorder

                Behavior on color {
                    ColorAnimation {
                        duration: Theme.durationNormal
                    }
                }

                FocusRing {
                    shown: tile.visualFocus
                }
            }

            contentItem: Item {
                Column {
                    anchors.centerIn: parent
                    width: parent.width - Theme.spaceMd

                    Text {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: tile.entry.name
                        color: tile.current ? Theme.colors.accent : Theme.colors.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }

                    Text {
                        width: parent.width
                        visible: tile.entry.primary && tile.height > 56
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Main display")
                        color: Theme.colors.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                }
            }
        }
    }
}
