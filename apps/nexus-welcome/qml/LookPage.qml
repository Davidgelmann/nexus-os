pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.AppKit
import Nexus.ShellKit
import Nexus.UI

StepPage {
    id: root

    readonly property list<string> modeNames: [qsTr("System"), qsTr("Light"), qsTr("Dark")]
    // The order in which the modes are shown.
    readonly property list<int> modes: [Theme.Mode.Light, Theme.Mode.Dark, Theme.Mode.System]

    property bool saveFailed: false

    function choose(mode: int): void {
        saveFailed = !Setup.setColorMode(mode);
    }

    function chooseAt(index: int): void {
        const card = cards.itemAt(index) as T.AbstractButton;
        if (!card)
            return;
        card.forceActiveFocus(Qt.TabFocusReason);
        choose(modes[index]);
    }

    preferredWidth: 680
    symbol: "contrast-symbolic"
    heading: qsTr("Choose your look")
    text: qsTr("Pick one to see it at once. System follows your desktop.")

    Item {
        Layout.fillWidth: true
        implicitHeight: row.implicitHeight

        RowLayout {
            id: row

            anchors.left: parent.left
            anchors.right: parent.right
            spacing: root.width < 560 ? Theme.spaceXs : Theme.spaceMd
            uniformCellSizes: true
            Accessible.role: Accessible.Grouping
            Accessible.name: qsTr("Color mode")

            Repeater {
                id: cards

                model: root.modes

                ModeCard {
                    required property int modelData
                    required property int index

                    Layout.fillWidth: true
                    objectName: "mode" + modelData
                    mode: modelData
                    text: root.modeNames[modelData]
                    current: ShellSettings.colorMode === modelData
                    onClicked: root.choose(modelData)
                    Keys.onLeftPressed: root.chooseAt(index - 1)
                    Keys.onRightPressed: root.chooseAt(index + 1)
                }
            }
        }

        // Flows to the chosen card.
        Rectangle {
            id: ring

            readonly property Item card: cards.count > 0 ? cards.itemAt(root.modes.indexOf(ShellSettings.colorMode)) : null
            readonly property real goalNear: card?.x ?? 0
            readonly property real goalFar: goalNear + (card?.width ?? 0)
            property Item restingOn: null

            function follow(): void {
                const travels = restingOn !== null && restingOn !== card;
                restingOn = card;
                span.moveTo(card?.x ?? 0, (card?.x ?? 0) + (card?.width ?? 0), travels);
            }

            onCardChanged: follow()
            onGoalNearChanged: follow()
            onGoalFarChanged: follow()

            visible: card !== null
            x: span.near
            width: span.far - span.near
            height: parent.height
            radius: Theme.radiusLg
            color: "transparent"
            border.width: 2
            border.color: Theme.colors.accent

            LiquidSpan {
                id: span
            }
        }
    }

    ColumnLayout {
        Layout.topMargin: Theme.spaceSm
        spacing: Theme.spaceXs

        NexusSwitch {
            objectName: "reducedMotion"
            Layout.fillWidth: true
            text: qsTr("Reduce motion")
            checked: ShellSettings.reducedMotion
            onToggled: {
                root.saveFailed = !Setup.setReducedMotion(checked);
                if (root.saveFailed)
                    checked = Qt.binding(() => ShellSettings.reducedMotion);
            }
        }

        NexusSwitch {
            objectName: "reducedTransparency"
            Layout.fillWidth: true
            text: qsTr("Reduce transparency")
            checked: ShellSettings.reducedTransparency
            onToggled: {
                root.saveFailed = !Setup.setReducedTransparency(checked);
                if (root.saveFailed)
                    checked = Qt.binding(() => ShellSettings.reducedTransparency);
            }
        }
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.saveFailed ? qsTr("The setting could not be saved. Check that your home folder is writable and not full.") : ""
        onDismissed: root.saveFailed = false
    }
}
