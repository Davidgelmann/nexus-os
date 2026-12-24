import QtQuick

// Marks the selected item of a row or column. It travels when `target` becomes
// another item and jumps when the layout moves the item it is already on.
// Place it in the same parent as the layout, which must sit at `offset`.
GlassSurface {
    id: root

    property Item target
    property bool vertical: false
    property point offset: Qt.point(0, 0)

    readonly property real goalNear: target ? vertical ? target.y : target.x : 0
    readonly property real goalFar: target ? vertical ? target.y + target.height : target.x + target.width : 0
    property Item restingOn: null

    // Reads the target directly, because the goal bindings update one by one.
    function follow(mayTravel: bool): void {
        const travels = mayTravel && restingOn !== null && restingOn !== target;
        restingOn = target;
        if (!target)
            return;
        const near = vertical ? target.y : target.x;
        span.moveTo(near, near + (vertical ? target.height : target.width), travels);
    }

    onTargetChanged: follow(true)
    onGoalNearChanged: follow(true)
    onGoalFarChanged: follow(true)
    onVerticalChanged: follow(false)

    visible: target !== null
    elevation: 0
    radius: Theme.radiusMd
    x: offset.x + (vertical ? target?.x ?? 0 : span.near)
    y: offset.y + (vertical ? span.near : target?.y ?? 0)
    width: vertical ? target?.width ?? 0 : span.far - span.near
    height: vertical ? span.far - span.near : target?.height ?? 0
    scale: target?.scale ?? 1

    LiquidSpan {
        id: span
    }
}
