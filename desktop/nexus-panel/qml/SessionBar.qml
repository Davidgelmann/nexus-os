pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// Lock, sleep and leave. Actions that close applications ask first.
Item {
    id: root

    property string confirming
    readonly property list<string> available: {
        const result = [];
        if (SessionActions.canLock)
            result.push("lock");
        if (SystemState.actions.includes("suspend"))
            result.push("sleep");
        if (SessionActions.canLogOut)
            result.push("log-out");
        if (SystemState.actions.includes("reboot"))
            result.push("restart");
        if (SystemState.actions.includes("power-off"))
            result.push("power");
        return result;
    }
    readonly property var labels: ({
            "lock": qsTr("Lock"),
            "sleep": qsTr("Sleep"),
            "log-out": qsTr("Log out"),
            "restart": qsTr("Restart"),
            "power": qsTr("Shut down")
        })
    readonly property var questions: ({
            "log-out": qsTr("Log out now?"),
            "restart": qsTr("Restart now?"),
            "power": qsTr("Shut down now?")
        })

    signal finished

    function choose(action: string): void {
        if (questions[action]) {
            confirming = action;
            cancelButton.forceActiveFocus(Qt.TabFocusReason);
        } else {
            perform(action);
        }
    }

    function cancel(): void {
        const index = available.indexOf(confirming);
        confirming = "";
        const button = repeater.itemAt(index);
        if (button)
            (button as T.AbstractButton).forceActiveFocus(Qt.TabFocusReason);
    }

    function perform(action: string): void {
        // Close first, so the popup is not on the screen after waking up.
        finished();
        switch (action) {
        case "lock":
            SessionActions.lock();
            break;
        case "log-out":
            SessionActions.logOut();
            break;
        case "sleep":
            SystemState.power.call("Perform", ["suspend"]);
            break;
        case "restart":
            SystemState.power.call("Perform", ["reboot"]);
            break;
        case "power":
            SystemState.power.call("Perform", ["power-off"]);
            break;
        }
    }

    visible: available.length > 0
    implicitHeight: 62

    // An action can disappear while it waits for an answer.
    onAvailableChanged: {
        if (confirming !== "" && !available.includes(confirming))
            confirming = "";
    }

    // Escape goes back first. A second one closes the popup.
    Keys.onEscapePressed: event => {
        if (confirming !== "")
            cancel();
        else
            event.accepted = false;
    }

    Row {
        id: actions

        anchors.fill: parent
        enabled: root.confirming === ""
        opacity: enabled ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }

        Repeater {
            id: repeater

            // Only the number, because a list would create all buttons again,
            // and lose the keyboard focus, whenever the battery changes.
            model: root.available.length

            T.AbstractButton {
                id: action

                required property int index
                readonly property string modelData: root.available[index] ?? ""

                width: actions.width / root.available.length
                height: actions.height
                text: root.labels[modelData] ?? ""
                focusPolicy: Qt.StrongFocus
                hoverEnabled: true
                onClicked: root.choose(modelData)
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()

                Accessible.role: Accessible.Button
                Accessible.name: text
                Accessible.onPressAction: click()

                contentItem: Item {
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 40
                        height: 40
                        radius: 20
                        color: Qt.alpha(Theme.colors.textPrimary, action.down ? 0.18 : action.hovered ? 0.13 : 0.07)
                        scale: action.down ? 0.94 : 1

                        Behavior on color {
                            ColorAnimation {
                                duration: Theme.durationFast
                            }
                        }
                        Behavior on scale {
                            NumberAnimation {
                                duration: Theme.durationFast
                            }
                        }

                        Glyph {
                            anchors.centerIn: parent
                            name: action.modelData
                        }

                        FocusRing {
                            radius: height / 2
                            shown: action.visualFocus
                        }
                    }

                    NexusLabel {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        text: action.text
                        role: NexusLabel.Role.Secondary
                        font.pixelSize: Theme.fontCaption
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        Accessible.ignored: true
                    }
                }
            }
        }
    }

    Item {
        id: confirmation

        anchors.fill: parent
        enabled: root.confirming !== ""
        visible: opacity > 0
        opacity: enabled ? 1 : 0
        transform: Translate {
            y: confirmation.enabled ? 0 : Theme.spaceSm

            Behavior on y {
                NumberAnimation {
                    duration: Theme.durationNormal
                    easing.type: Easing.OutCubic
                }
            }
        }

        // Keeps the text while it fades out.
        property string action
        Connections {
            target: root

            function onConfirmingChanged(): void {
                if (root.confirming !== "")
                    confirmation.action = root.confirming;
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: Theme.spaceXs
            anchors.right: answers.left
            anchors.rightMargin: Theme.spaceSm

            NexusLabel {
                width: parent.width
                text: root.questions[confirmation.action] ?? ""
                font.weight: Font.DemiBold
                Accessible.role: Accessible.AlertMessage
            }

            NexusLabel {
                width: parent.width
                text: qsTr("Save your work first.")
                role: NexusLabel.Role.Secondary
                font.pixelSize: Theme.fontCaption
            }
        }

        Row {
            id: answers

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spaceSm

            TextButton {
                id: cancelButton

                text: qsTr("Cancel")
                onClicked: root.cancel()
                KeyNavigation.right: confirmButton
                KeyNavigation.tab: confirmButton
            }

            TextButton {
                id: confirmButton

                text: root.labels[confirmation.action] ?? ""
                primary: true
                onClicked: {
                    const chosen = root.confirming;
                    root.confirming = "";
                    root.perform(chosen);
                }
                KeyNavigation.tab: cancelButton
            }
        }
    }
}
