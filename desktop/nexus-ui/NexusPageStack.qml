import QtQuick

// Shows one of its child pages. A change fades the old page out while the new
// one slides in from the direction of travel. The old page is disabled at once,
// so it cannot keep keyboard focus or take a click while it fades.
Item {
    id: root

    default property alias pages: container.children
    property int currentIndex: 0
    // Travel along the x axis, to match a horizontal navigation bar.
    property bool horizontal: false

    readonly property bool settled: progress === 1
    readonly property int travel: 24

    property real progress: 1
    property int shownIndex: -1
    // Which way pages move: 1 forward, -1 back.
    property int direction: 1
    // Opacity and offset of each page when the transition began. A change during
    // a running transition continues from there, so nothing jumps.
    property list<real> startOpacity: []
    property list<real> startOffset: []

    function pageAt(index: int): Item {
        return index >= 0 && index < pages.length ? pages[index] as Item : null;
    }

    function arrange(): void {
        for (let i = 0; i < pages.length; ++i) {
            const page = pageAt(i);
            const entering = i === shownIndex;
            const leaving = !entering && progress < 1 && startOpacity[i] > 0;
            let offset = 0;
            if (entering) {
                offset = startOffset[i] * (1 - progress);
                page.opacity = startOpacity[i] + (1 - startOpacity[i]) * progress;
            } else if (leaving) {
                // Gone halfway, so the texts of two pages barely overlap.
                offset = startOffset[i] + (-direction * travel - startOffset[i]) * progress;
                page.opacity = startOpacity[i] * Math.max(0, 1 - 2 * progress);
            }
            page.width = width;
            page.height = height;
            page.x = horizontal ? offset : 0;
            page.y = horizontal ? 0 : offset;
            page.enabled = entering;
            page.visible = entering || leaving;
        }
    }

    function show(index: int): void {
        if (index === shownIndex)
            return;
        const first = shownIndex < 0;
        transition.stop();
        direction = index > shownIndex ? 1 : -1;
        const opacities = [];
        const offsets = [];
        for (let i = 0; i < pages.length; ++i) {
            const page = pageAt(i);
            const seen = !first && page.visible && page.opacity > 0;
            opacities.push(seen ? page.opacity : 0);
            offsets.push(seen ? (horizontal ? page.x : page.y) : direction * travel);
        }
        startOpacity = opacities;
        startOffset = offsets;
        shownIndex = index;
        if (first || Theme.reducedMotion) {
            progress = 1;
        } else {
            progress = 0;
            transition.start();
        }
        arrange();
    }

    onCurrentIndexChanged: {
        if (shownIndex >= 0)
            show(currentIndex);
    }
    onProgressChanged: arrange()
    onWidthChanged: arrange()
    onHeightChanged: arrange()
    onHorizontalChanged: arrange()
    Component.onCompleted: show(currentIndex)

    Item {
        id: container

        anchors.fill: parent
    }

    NumberAnimation {
        id: transition

        target: root
        property: "progress"
        to: 1
        duration: Theme.durationSlow
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Theme.easeGlide
    }
}
