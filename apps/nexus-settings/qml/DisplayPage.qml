import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    required property DisplaySettings settings
    property int selectedId: -1
    property string error

    readonly property var displays: settings.displays
    readonly property var display: displays.find(display => display.id === selectedId) ?? displays[0] ?? null
    readonly property var others: displays.filter(other => other.placed && other.id !== display?.id)
    readonly property bool inUse: display?.enabled ?? false

    function displayName(other: var): string {
        return other.label === other.name ? other.name : qsTr("%1 (%2)").arg(other.label).arg(other.name);
    }

    function placeOptions(): var {
        const sides = [["left", qsTr("Left of %1")], ["right", qsTr("Right of %1")], ["above", qsTr("Above %1")], ["below", qsTr("Below %1")]];
        const options = [];
        for (const other of others)
            for (const [side, text] of sides)
                options.push({
                    value: side + " " + other.id,
                    label: text.arg(other.name)
                });
        return options;
    }

    // Side of the display that it touches now.
    function currentPlace(): string {
        for (const other of others) {
            if (display.x + display.width === other.x)
                return "left " + other.id;
            if (other.x + other.width === display.x)
                return "right " + other.id;
            if (display.y + display.height === other.y)
                return "above " + other.id;
            if (other.y + other.height === display.y)
                return "below " + other.id;
        }
        return "";
    }

    function readOnce(): void {
        if (visible && !settings.ready)
            settings.load();
    }

    objectName: "displayPage"
    title: qsTr("Displays")
    onVisibleChanged: readOnce()
    Component.onCompleted: readOnce()

    Connections {
        target: root.settings

        function onFailed(message: string): void {
            root.error = message;
        }

        function onStateChanged(): void {
            if (root.settings.confirming)
                question.show();
            else
                question.close();
        }
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.error
        onDismissed: root.error = ""
    }

    NexusCard {
        Layout.fillWidth: true
        visible: root.settings.unavailableReason.length > 0

        EmptyState {
            objectName: "displaysUnavailable"
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceMd
            Layout.bottomMargin: Theme.spaceMd
            symbol: "monitor-symbolic"
            title: qsTr("The displays cannot be read")
            text: qsTr("This needs a NEXUS session and the package libkscreen-bin. Answer of the system: %1").arg(root.settings.unavailableReason)

            NexusButton {
                text: qsTr("Try again")
                onClicked: root.settings.load()
            }
        }
    }

    ConnectCard {
        visible: root.settings.ready
        title: qsTr("Arrangement")
        description: root.others.length > 0 ? qsTr("Drag a display to where it stands on your desk, or use Position below.") : ""

        DisplayArrangement {
            Layout.fillWidth: true
            displays: root.displays
            selectedId: root.display?.id ?? -1
            onSelected: id => root.selectedId = id
            onMoved: (id, x, y) => root.settings.moveTo(id, x, y)
        }

        // Also reaches displays that are off, which are not in the plan.
        SettingRow {
            Layout.fillWidth: true
            visible: root.displays.length > 1
            text: qsTr("Display")

            NexusSelect {
                objectName: "displaySelect"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                accessibleName: qsTr("Display")
                options: root.displays.map(display => ({
                            value: display.id,
                            label: display.enabled ? root.displayName(display) : qsTr("%1, off").arg(root.displayName(display))
                        }))
                currentValue: root.display?.id
                onSelected: id => root.selectedId = id
            }
        }
    }

    ConnectCard {
        visible: root.settings.ready && root.display !== null
        title: root.display?.label ?? ""
        description: root.display?.label !== root.display?.name ? root.display?.name ?? "" : ""

        ToggleRow {
            visible: root.displays.length > 1
            switchName: "displayEnabled"
            text: qsTr("Use this display")
            value: root.inUse
            onEdited: on => root.settings.setEnabled(root.display.id, on)
        }

        ToggleRow {
            visible: root.displays.length > 1 && root.inUse
            enabled: !(root.display?.primary ?? true)
            switchName: "displayPrimary"
            text: qsTr("Main display")
            description: root.display?.primary ? qsTr("To change it, choose another display and make that one the main display.") : qsTr("The panel and the dock are on the main display.")
            value: root.display?.primary ?? false
            onEdited: on => {
                if (on)
                    root.settings.setPrimary(root.display.id);
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: root.inUse
            text: qsTr("Resolution")

            NexusSelect {
                objectName: "displayResolution"
                Layout.fillWidth: true
                accessibleName: qsTr("Resolution")
                options: root.display?.resolutions ?? []
                currentValue: root.display?.resolution
                onSelected: value => root.settings.setResolution(root.display.id, value)
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: root.inUse
            text: qsTr("Refresh rate")

            NexusSelect {
                objectName: "displayRefreshRate"
                Layout.fillWidth: true
                accessibleName: qsTr("Refresh rate")
                options: root.display?.refreshRates ?? []
                currentValue: root.display?.modeId
                onSelected: value => root.settings.setMode(root.display.id, value)
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: root.inUse
            text: qsTr("Scale")
            description: qsTr("Makes text and controls larger.")

            NexusSelect {
                objectName: "displayScale"
                Layout.fillWidth: true
                accessibleName: qsTr("Scale")
                options: root.display?.scales ?? []
                currentValue: root.display?.scale
                onSelected: value => root.settings.setScale(root.display.id, value)
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: root.inUse
            text: qsTr("Rotation")

            SegmentedControl {
                objectName: "displayRotation"
                accessibleName: qsTr("Rotation")
                options: [
                    {
                        value: 1,
                        label: qsTr("0°")
                    },
                    {
                        value: 2,
                        label: qsTr("90°")
                    },
                    {
                        value: 4,
                        label: qsTr("180°")
                    },
                    {
                        value: 8,
                        label: qsTr("270°")
                    }
                ]
                currentValue: root.display?.rotation ?? 1
                onSelected: value => root.settings.setRotation(root.display.id, value)
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: root.inUse && root.others.length > 0
            text: qsTr("Position")
            description: root.display?.mirrorOf ? qsTr("Shows the same picture as another display. A position gives it its own.") : ""

            NexusSelect {
                objectName: "displayPosition"
                Layout.fillWidth: true
                accessibleName: qsTr("Position")
                options: root.placeOptions()
                currentValue: root.display?.mirrorOf ? "" : root.currentPlace()
                onSelected: value => {
                    const [side, other] = value.split(" ");
                    root.settings.place(root.display.id, side, Number(other));
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.settings.ready
        spacing: Theme.spaceSm

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Secondary
            text: root.settings.applying ? qsTr("Changing the displays…") : root.settings.modified ? qsTr("Changes are not applied yet.") : ""
        }

        NexusButton {
            objectName: "displayReset"
            enabled: root.settings.modified && !root.settings.applying
            text: qsTr("Undo")
            onClicked: root.settings.reset()
        }

        NexusButton {
            objectName: "displayApply"
            kind: NexusButton.Kind.Primary
            enabled: root.settings.modified && !root.settings.applying
            text: qsTr("Apply")
            onClicked: {
                root.error = "";
                root.settings.apply();
            }
        }
    }

    // Closed by the state of the settings, so both always agree.
    NexusDialog {
        id: question

        objectName: "keepQuestion"
        title: qsTr("Keep these display settings?")
        text: root.settings.secondsLeft === 1 ? qsTr("The old settings come back in 1 second.") : qsTr("The old settings come back in %1 seconds.").arg(root.settings.secondsLeft)
        confirmText: qsTr("Keep")
        cancelText: qsTr("Go back")
        closeOnAccept: false
        onAccepted: root.settings.keep()
        onRejected: root.settings.revert()
    }
}
