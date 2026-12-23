import QtQuick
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
    }
}
