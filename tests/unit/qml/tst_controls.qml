import QtQuick
import QtQuick.Layouts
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
    }
}
