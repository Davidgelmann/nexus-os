pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI
import Nexus.ShellKit

// The visible dock. Slot 0 is the launcher button and slot N + 1 belongs to
// entry N of the model.
//
// Icons near the pointer grow and lift, and push the others aside. Both follow
// from one bell curve f(d) = cos²(πd / 2R) of the distance d to the pointer:
// an icon grows by f, and moves by the integral of f. So the gaps stay even,
// nothing depends on the order of evaluation, and the point below the pointer
// never moves. That is why slotAt() can use the resting positions.
Item {
    id: root

    required property DockModel dockModel
    property int preferredIconSize: 48
    property bool autoHide: false
    property bool launcherAvailable: true
    // The menu keeps the dock on the screen and its icon marked.
    property bool menuOpen: false

    signal launcherRequested
    // `center` is the horizontal centre of the icon in this item. An empty key
    // asks for the menu of the dock itself.
    signal menuRequested(key: string, center: real)

    readonly property int gap: Theme.spaceSm
    readonly property int padding: Theme.spaceSm
    readonly property int separatorWidth: Theme.spaceMd
    readonly property int indicatorSpace: Theme.spaceSm
    readonly property int edgeMargin: Theme.spaceSm
    readonly property real growth: 0.2
    readonly property int minimumIconSize: 16

    readonly property int slotCount: 1 + dockModel.pinnedCount + dockModel.runningCount
    readonly property bool separated: dockModel.pinnedCount > 0 && dockModel.runningCount > 0
    // The largest size up to the preferred one at which everything fits.
    readonly property int fittingIconSize: {
        const space = width - 2 * (Theme.spaceSm + padding) + gap - (separated ? separatorWidth : 0);
        // The hover effect makes the dock wider by up to this many cells.
        const cells = slotCount + growth * reach;
        return Math.max(minimumIconSize, Math.min(preferredIconSize, Math.floor(space / cells) - gap));
    }
    readonly property real cell: fittingIconSize + gap
    readonly property real restingWidth: slotCount * cell - gap + (separated ? separatorWidth : 0) + 2 * padding
    readonly property int middle: Math.floor(width / 2)

    // Height of the glass and of what maximised windows leave free.
    readonly property int bodyHeight: fittingIconSize + 2 * padding + indicatorSpace / 2
    readonly property int reservedHeight: bodyHeight + edgeMargin + Theme.spaceXs
    readonly property int restingTop: height - edgeMargin - bodyHeight
    // Follow the size that fits when applications come and go.
    property real iconSize: fittingIconSize
    readonly property real glassTop: restingTop + fittingIconSize - iconSize

    // Room for the largest icons, the label and the shadow.
    implicitHeight: preferredIconSize + 2 * padding + edgeMargin + Math.ceil(preferredIconSize * growth) + 72

    // Pointer. All positions here are relative to `middle`.
    readonly property real reach: 2.4
    property real pointer: 0
    property real influence: pointerInside && dragKey === "" ? 1 : 0
    readonly property bool pointerNear: area.containsMouse
    readonly property bool pointerInside: pointerNear && slideOffset < 1
    readonly property int hoveredSlot: pointerInside ? slotAt(pointer) : -1

    // Counts changes of the model, which calls such as nameAt() do not notice.
    property int revision: 0

    property string dragKey: ""
    property string dropKey: ""
    property string menuKey: ""

    // Hiding
    property bool peeking: false
    property bool lingering: false
    readonly property bool shown: !autoHide || lingering || peeking || menuOpen || dragKey !== "" || dropArea.containsDrag
    readonly property real slideDistance: bodyHeight + edgeMargin + Math.ceil(preferredIconSize * growth)
    property real slideOffset: shown ? 0 : slideDistance

    function peek(): void {
        peeking = true;
        peekTimer.restart();
    }

    // Left edge of the icon at rest. Whole pixels keep icons sharp.
    function slotPosition(slot: int): real {
        const first = Math.round(-restingWidth / 2) + padding;
        return first + slot * cell + (separated && slot > dockModel.pinnedCount ? separatorWidth : 0);
    }

    // The slot at this position, or -1.
    function slotAt(position: real): int {
        if (Math.abs(position) > restingWidth / 2) {
            return -1;
        }
        let best = -1;
        let distance = Number.MAX_VALUE;
        for (let slot = 0; slot < slotCount; ++slot) {
            const candidate = Math.abs(slotPosition(slot) + fittingIconSize / 2 - position);
            if (candidate < distance) {
                distance = candidate;
                best = slot;
            }
        }
        return best;
    }

    // 1 below the pointer, 0 from `reach` cells away.
    function swell(position: real): real {
        const distance = Math.abs(position - pointer) / (reach * cell);
        return distance >= 1 ? 0 : influence * Math.pow(Math.cos(distance * Math.PI / 2), 2);
    }

    function shift(position: real): real {
        const range = reach * cell;
        const distance = Math.max(-range, Math.min(range, position - pointer));
        return influence * growth * (distance / 2 + range / (2 * Math.PI) * Math.sin(Math.PI * distance / range));
    }

    Connections {
        target: root.dockModel

        function onDataChanged(): void {
            ++root.revision;
        }
        function onRowsInserted(): void {
            ++root.revision;
        }
    }

    onPointerNearChanged: {
        if (pointerNear) {
            hideTimer.stop();
            if (!lingering) {
                revealTimer.restart();
            }
        } else {
            revealTimer.stop();
            hideTimer.restart();
        }
    }
    onMenuOpenChanged: {
        if (!menuOpen) {
            menuKey = "";
            // The pointer may be on the dock, which it reaches only now.
            lingering = true;
            if (!pointerNear) {
                hideTimer.restart();
            }
        }
    }

    // A short wait, so passing the screen edge does not reveal the dock.
    Timer {
        id: revealTimer

        interval: 80
        onTriggered: root.lingering = true
    }
    Timer {
        id: hideTimer

        interval: 500
        onTriggered: root.lingering = false
    }
    Timer {
        id: peekTimer

        interval: 3000
        onTriggered: root.peeking = false
    }

    Behavior on iconSize {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }
    Behavior on influence {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.OutCubic
        }
    }
    Behavior on slideOffset {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: root.shown ? Easing.OutCubic : Easing.InCubic
        }
    }

    // Takes the pointer from the glass down to the edge of the screen, where a
    // mouse arrives without aiming. While the dock is hidden this strip is what
    // brings it back.
    SurfaceRegion {
        readonly property real strip: root.slideOffset > 0 ? 2 : root.edgeMargin

        x: body.x
        width: body.width
        y: root.height - strip
        height: strip
        blur: false
        input: true
    }

    Item {
        id: slider

        width: root.width
        height: root.height
        y: root.slideOffset

        ShellSurface {
            id: body

            property real restingWidth: root.restingWidth
            readonly property real leftEdge: Math.round(-restingWidth / 2)
            readonly property real rightEdge: leftEdge + restingWidth

            x: root.middle + leftEdge + root.shift(leftEdge)
            y: root.glassTop
            width: restingWidth + root.shift(rightEdge) - root.shift(leftEdge)
            height: root.height - root.edgeMargin - y
            radius: Theme.radiusLg + Theme.spaceXs
            input: true
            // The edge strip above stays, the glass behind the edge does not.
            visible: root.slideOffset < root.slideDistance

            Behavior on restingWidth {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }
        }

        Rectangle {
            id: separator

            property real restingX: root.slotPosition(root.dockModel.pinnedCount) + root.cell + (root.separatorWidth - root.gap) / 2

            x: Math.round(root.middle + restingX + root.shift(restingX))
            y: root.restingTop + Math.round((root.bodyHeight - height) / 2)
            width: 1
            height: Math.round(root.fittingIconSize * 0.6)
            color: Theme.colors.controlBorder
            opacity: root.separated ? 0.5 : 0
            Accessible.ignored: true

            Behavior on restingX {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }
        }

        MouseArea {
            id: area

            property string pressedKey: ""
            property int pressedSlot: -1
            property real pressedAt: 0
            property real grabOffset: 0
            property real wheelTravel: 0

            function click(button: int): void {
                if (pressedSlot < 0) {
                    if (button === Qt.RightButton) {
                        root.menuRequested("", root.middle + root.pointer);
                    }
                    return;
                }
                if (button === Qt.RightButton) {
                    root.menuKey = pressedKey;
                    root.menuRequested(pressedKey, root.middle + root.slotPosition(pressedSlot) + root.fittingIconSize / 2);
                } else if (pressedSlot === 0) {
                    root.launcherRequested();
                } else if (button === Qt.MiddleButton) {
                    root.dockModel.newInstance(pressedKey);
                } else {
                    root.dockModel.activate(pressedKey);
                }
            }

            // Does not slide, so it reaches the edge of the screen while the
            // dock is hidden.
            y: root.restingTop - root.slideOffset
            width: parent.width
            height: root.height - root.restingTop
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton

            onPositionChanged: mouse => {
                root.pointer = mouse.x - root.middle;
                if (pressedButtons === Qt.LeftButton && pressedKey !== "" && root.dragKey === "" && Math.abs(root.pointer - pressedAt) > Theme.spaceSm) {
                    root.dockModel.beginMove(pressedKey);
                    root.dragKey = pressedKey;
                }
                if (root.dragKey !== "") {
                    const slot = root.slotAt(root.pointer - grabOffset + root.fittingIconSize / 2);
                    if (slot > 0) {
                        root.dockModel.moveTo(root.dragKey, slot - 1);
                    }
                }
            }
            onEntered: root.pointer = mouseX - root.middle
            onPressed: mouse => {
                root.pointer = mouse.x - root.middle;
                pressedAt = root.pointer;
                pressedSlot = root.pointerInside ? root.slotAt(root.pointer) : -1;
                pressedKey = pressedSlot > 0 ? root.dockModel.keyAt(pressedSlot - 1) : "";
                grabOffset = root.pointer - root.slotPosition(pressedSlot);
            }
            onReleased: mouse => {
                if (root.dragKey !== "") {
                    root.dragKey = "";
                    root.dockModel.finishMove(true);
                } else if (root.slotAt(mouse.x - root.middle) === pressedSlot && mouse.y >= 0) {
                    click(mouse.button);
                }
                pressedSlot = -1;
            }
            onCanceled: {
                if (root.dragKey !== "") {
                    root.dragKey = "";
                    root.dockModel.finishMove(false);
                }
                pressedSlot = -1;
            }
            onWheel: wheel => {
                // Touchpads send many small steps.
                wheelTravel += wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x;
                if (Math.abs(wheelTravel) >= 120) {
                    root.dockModel.cycle(root.dockModel.keyAt(root.hoveredSlot - 1), wheelTravel > 0 ? -1 : 1);
                    wheelTravel = 0;
                }
            }
        }

        Item {
            id: launcherButton

            readonly property real restingX: root.slotPosition(0)
            property real animatedX: restingX
            readonly property real center: animatedX + root.iconSize / 2

            x: root.middle + animatedX + root.shift(center)
            y: root.glassTop + root.padding
            width: root.iconSize
            height: root.iconSize

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Applications")
            Accessible.onPressAction: root.launcherRequested()

            Behavior on animatedX {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }

            LauncherMark {
                anchors.fill: parent
                hovered: root.hoveredSlot === 0
                pressed: area.pressed && area.pressedSlot === 0
                opacity: root.launcherAvailable ? 1 : 0.45
                transformOrigin: Item.Bottom
                scale: 1 + root.growth * root.swell(launcherButton.center)
            }
        }

        Repeater {
            model: root.dockModel

            DockEntry {
                id: entry

                readonly property bool dragged: root.dragKey === key

                restingX: slot < 0 ? animatedX : root.slotPosition(slot + 1)
                size: root.iconSize
                resolution: Math.ceil(root.fittingIconSize * (root.influence > 0 ? 1 + root.growth : 1))
                swell: dragged ? 0.6 : root.swell(animatedX + size / 2)
                growth: root.growth
                pressed: area.pressed && area.pressedKey === key && root.dragKey === ""
                highlighted: root.dropKey === key || root.menuKey === key
                following: dragged
                hidden: root.slideOffset >= root.slideDistance

                x: dragged ? root.middle + root.pointer - area.grabOffset : root.middle + animatedX + root.shift(animatedX + size / 2)
                y: root.glassTop + root.padding
                z: dragged ? 1 : 0

                // Nobody sees the mark on a dock that is hidden.
                onAttentionChanged: {
                    if (attention) {
                        root.peek();
                    }
                }
                onActivated: root.dockModel.activate(key)
                onMenuRequested: {
                    root.menuKey = key;
                    root.menuRequested(key, root.middle + restingX + size / 2);
                }
                onSettled: root.dockModel.publishGeometry(key, entry)

                Connections {
                    target: root.dockModel

                    function onWindowsChanged(key: string): void {
                        if (key === entry.key) {
                            root.dockModel.publishGeometry(key, entry);
                        }
                    }
                }
            }
        }

        // Files dragged from another program.
        DropArea {
            id: dropArea

            function keyBelow(position: real): string {
                return root.dockModel.keyAt(root.slotAt(position - root.middle) - 1);
            }

            y: area.y
            width: area.width
            height: area.height
            onEntered: drag => {
                drag.accepted = drag.hasUrls;
                root.dropKey = drag.hasUrls ? keyBelow(drag.x) : "";
            }
            onPositionChanged: drag => {
                root.dropKey = keyBelow(drag.x);
                drag.accepted = root.dropKey !== "";
            }
            onExited: root.dropKey = ""
            onDropped: drop => {
                const key = keyBelow(drop.x);
                root.dropKey = "";
                if (key !== "" && drop.hasUrls) {
                    root.dockModel.openUrls(key, drop.urls);
                    drop.accept(Qt.CopyAction);
                }
            }
        }

        DockTooltip {
            objectName: "dockTooltip"

            readonly property int slot: root.hoveredSlot
            readonly property real target: root.slotPosition(slot) + root.fittingIconSize / 2

            text: root.revision < 0 ? "" : slot === 0 ? (root.launcherAvailable ? qsTr("Applications") : qsTr("Applications are not available")) : root.dockModel.nameAt(slot - 1)
            wanted: slot >= 0 && text !== "" && !area.pressed && !root.menuOpen && root.shown
            center: root.middle + target
            limit: root.width
            y: root.restingTop - height - Theme.spaceXs - Math.ceil(root.fittingIconSize * root.growth * 0.8)
        }
    }
}
