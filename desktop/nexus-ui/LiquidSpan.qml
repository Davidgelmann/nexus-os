import QtQuick

// Two edges that travel to a new place like a drop: the edge in front arrives
// first and the one behind catches up, so the span stretches on the way.
ParallelAnimation {
    id: root

    property real near: 0
    property real far: 0
    readonly property alias goalNear: nearAnimation.to
    readonly property alias goalFar: farAnimation.to

    // Changing the duration of a running animation would leave the span short of
    // its goal, so the durations are set in moveTo() and travel ends here.
    readonly property bool still: Theme.reducedMotion
    onStillChanged: {
        if (running) {
            stop();
            near = goalNear;
            far = goalFar;
        }
    }

    function moveTo(newNear: real, newFar: real, animated: bool): void {
        if (running && newNear === goalNear && newFar === goalFar)
            return;
        stop();
        const forward = newNear + newFar > near + far;
        nearAnimation.duration = forward ? Theme.durationSlow : Theme.durationNormal;
        farAnimation.duration = forward ? Theme.durationNormal : Theme.durationSlow;
        nearAnimation.to = newNear;
        farAnimation.to = newFar;
        if (animated && !Theme.reducedMotion) {
            start();
        } else {
            near = newNear;
            far = newFar;
        }
    }

    NumberAnimation {
        id: nearAnimation

        target: root
        property: "near"
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Theme.easeGlide
    }

    NumberAnimation {
        id: farAnimation

        target: root
        property: "far"
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Theme.easeGlide
    }
}
