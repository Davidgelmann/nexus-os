import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import QtTest
import Nexus.UI

Item {
    id: root

    width: 400
    height: 300

    NavigationBar {
        id: navigation

        width: 200
        currentId: "a"
        items: [
            {
                id: "a",
                label: "First"
            },
            {
                id: "b",
                label: "Second"
            }
        ]
    }

    SegmentedControl {
        id: segments

        y: 150
        width: 300
        currentValue: 0
        options: [
            {
                value: 0,
                label: "Zero"
            },
            {
                value: 1,
                label: "One"
            }
        ]
        onSelected: value => currentValue = value
    }

    NexusCard {
        id: narrowCard

        x: 210
        width: 180

        NexusSwitch {
            id: longSwitch

            Layout.fillWidth: true
            text: "A long translated text that needs several lines in a narrow window"
        }

        NexusLabel {
            id: longWord

            Layout.fillWidth: true
            text: "Betriebssystemversionsbezeichnung"
        }
    }

    NexusPage {
        id: page

        y: 210
        width: 400
        height: 90

        Item {
            Layout.preferredHeight: 300
        }

        NexusSwitch {
            id: lowSwitch

            Layout.fillWidth: true
            text: "Below the fold"
        }
    }

    NexusSwitch {
        id: freeSwitch

        x: 210
        y: 150
        width: 180
    }

    NexusPageStack {
        id: stack

        width: 200
        height: 100

        Item {}
        Item {}
        Item {}
    }

    SignalSpy {
        id: activatedSpy

        target: navigation
        signalName: "activated"
    }

    TestCase {
        name: "Controls"
        when: windowShown

        function init() {
            activatedSpy.clear();
            segments.currentValue = 0;
            page.contentY = 0;
            Theme.reducedMotion = true;
            navigation.compact = false;
            navigation.width = 200;
            navigation.currentId = "a";
            segments.width = 300;
            freeSwitch.checked = false;
            waitForPolish(root.Window.window);
            Theme.reducedMotion = false;
        }

        function cleanup() {
            Theme.reducedMotion = false;
        }

        function pillOf(control: Item): Item {
            return findChild(control, "selectionPill");
        }

        // Compares scene geometry, so it holds for any nesting.
        function isOn(pill: Item, text: string): bool {
            const item = labelled(pill.parent, text);
            const at = item.mapToItem(root, 0, 0);
            const pillAt = pill.mapToItem(root, 0, 0);
            return pill.visible && Math.abs(at.x - pillAt.x) < 0.01 && Math.abs(at.y - pillAt.y) < 0.01 && Math.abs(item.width - pill.width) < 0.01 && Math.abs(item.height - pill.height) < 0.01;
        }

        function labelled(parent: Item, text: string): Item {
            for (const child of parent.children) {
                if (child instanceof T.AbstractButton && child.text === text)
                    return child;
                const found = labelled(child, text);
                if (found)
                    return found;
            }
            return null;
        }

        function test_pillTravelsToCurrentItem_data() {
            return [
                {
                    tag: "vertical",
                    compact: false
                },
                {
                    tag: "compact",
                    compact: true
                }
            ];
        }

        function test_pillTravelsToCurrentItem(data) {
            navigation.compact = data.compact;
            waitForPolish(root.Window.window);
            const pill = pillOf(navigation);
            verify(isOn(pill, "First"), "a layout change does not animate");
            const length = () => data.compact ? pill.width : pill.height;
            const rest = length();
            let longest = rest;
            const track = () => longest = Math.max(longest, length());
            pill.widthChanged.connect(track);
            pill.heightChanged.connect(track);
            navigation.currentId = "b";
            verify(!isOn(pill, "Second"), "the pill travels over time");
            tryVerify(() => isOn(pill, "Second"), 2000);
            pill.widthChanged.disconnect(track);
            pill.heightChanged.disconnect(track);
            verify(longest > rest * 1.1, `the pill stretches on the way, longest ${longest} of ${rest}`);
        }

        function test_pillJumpsWithReducedMotion() {
            Theme.reducedMotion = true;
            navigation.currentId = "b";
            verify(isOn(pillOf(navigation), "Second"));
            segments.currentValue = 1;
            verify(isOn(pillOf(segments), "One"));
        }

        // The switch that turns motion off is travelling itself at that moment.
        function test_reducedMotionEndsTravel() {
            segments.currentValue = 1;
            verify(!isOn(pillOf(segments), "One"));
            Theme.reducedMotion = true;
            verify(isOn(pillOf(segments), "One"));
        }

        function test_pillFollowsResize() {
            segments.width = 200;
            tryVerify(() => labelled(segments, "One").width < 100);
            verify(isOn(pillOf(segments), "Zero"));
            navigation.width = 120;
            tryVerify(() => labelled(navigation, "First").width === 120);
            verify(isOn(pillOf(navigation), "First"));
        }

        function test_pillHidesWithoutSelection() {
            navigation.currentId = "none";
            verify(!pillOf(navigation).visible);
            navigation.currentId = "b";
            verify(isOn(pillOf(navigation), "Second"), "it appears in place");
        }

        function test_segmentPillLands() {
            const pill = pillOf(segments);
            segments.currentValue = 1;
            verify(!isOn(pill, "One"));
            tryVerify(() => isOn(pill, "One"), 2000);
        }

        function test_switchKnobTravels() {
            const knob = findChild(freeSwitch, "knob");
            compare(knob.x, 4);
            compare(knob.width, 16);
            mousePress(freeSwitch);
            tryCompare(knob, "width", 21);
            mouseRelease(freeSwitch);
            verify(freeSwitch.checked);
            tryCompare(knob, "x", 24, 2000);
            tryCompare(knob, "width", 16, 2000);
            Theme.reducedMotion = true;
            freeSwitch.checked = false;
            compare(knob.x, 4);
            compare(knob.width, 16);
        }

        function test_pressScalesOnlyWithMotion() {
            const item = labelled(navigation, "Second");
            mousePress(item);
            tryVerify(() => item.scale < 0.98);
            mouseRelease(item);
            tryCompare(item, "scale", 1);
            Theme.reducedMotion = true;
            mousePress(item);
            compare(item.scale, 1);
            mouseRelease(item);
        }

        function test_longTextStaysInside() {
            verify(longSwitch.contentItem.lineCount > 1);
            verify(longSwitch.height >= longSwitch.contentItem.contentHeight, "the switch grows with its text");
            verify(longWord.contentWidth <= longWord.width, "a long word breaks");
        }

        function test_pageShowsFocusedControl() {
            lowSwitch.forceActiveFocus(Qt.TabFocusReason);
            const top = lowSwitch.mapToItem(page, 0, 0).y;
            verify(top >= 0 && top + lowSwitch.height <= page.height, `top is ${top}`);
        }

        function test_pageScrollsWithKeyboard_data() {
            return [
                {
                    tag: "Page Down",
                    key: Qt.Key_PageDown
                },
                {
                    tag: "Down",
                    key: Qt.Key_Down
                }
            ];
        }

        function test_pageScrollsWithKeyboard(data) {
            page.forceActiveFocus(Qt.TabFocusReason);
            keyClick(data.key);
            verify(page.contentY > 0);
        }

        function test_navigationReportsClick() {
            mouseClick(navigation, 20, Theme.controlHeight + Theme.spaceXs + 10);
            compare(activatedSpy.count, 1);
            compare(activatedSpy.signalArguments[0][0], "b");
        }

        function test_segmentedControlUsesArrowKeys() {
            mouseClick(segments, 20, 20);
            keyClick(Qt.Key_Right);
            compare(segments.currentValue, 1);
            keyClick(Qt.Key_Right);
            compare(segments.currentValue, 1, "stops at the last option");
            keyClick(Qt.Key_Left);
            compare(segments.currentValue, 0);
        }

        function test_pageStackContinuesWhenInterrupted_data() {
            return [
                {
                    tag: "back to the first page",
                    next: 0
                },
                {
                    tag: "on to a third page",
                    next: 2
                }
            ];
        }

        function test_pageStackContinuesWhenInterrupted(data) {
            stack.currentIndex = 0;
            tryVerify(() => stack.settled);
            stack.currentIndex = 1;
            tryVerify(() => stack.progress > 0.02);
            const before = [0, 1].map(i => [stack.pages[i].y, stack.pages[i].opacity]);
            stack.currentIndex = data.next;
            for (const i of [0, 1]) {
                fuzzyCompare(stack.pages[i].y, before[i][0], 0.01, `page ${i} did not jump`);
                fuzzyCompare(stack.pages[i].opacity, before[i][1], 0.01, `page ${i} did not blink`);
            }
            compare(stack.pages[1].enabled, false);
            tryVerify(() => stack.settled);
            for (const i of [0, 1, 2])
                compare(stack.pages[i].visible, i === data.next);
            compare(stack.pages[data.next].y, 0);
            compare(stack.pages[data.next].opacity, 1);
        }
    }
}
