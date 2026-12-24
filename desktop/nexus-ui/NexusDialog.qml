import QtQuick
import QtQuick.Layouts

// Modal question or form inside the window. Children go between the text and the
// buttons. `accepted` is sent by the confirm button, which does not close the
// dialog if `closeOnAccept` is off.
OverlayItem {
    id: root

    property string title
    property string text
    property string confirmText: qsTr("OK")
    property string cancelText: qsTr("Cancel")
    property bool destructive: false
    property bool confirmEnabled: true
    property bool closeOnAccept: true
    property int preferredWidth: 440
    default property alias fields: body.data

    signal accepted
    signal rejected

    function accept(): void {
        if (!confirmEnabled)
            return;
        // Closed first, so a handler can open the next dialog.
        if (closeOnAccept)
            close();
        accepted();
    }

    function reject(): void {
        close();
        rejected();
    }

    // A form takes the first input. A destructive question starts on Cancel.
    onOpened: {
        const input = body.nextItemInFocusChain(true);
        if (body.children.length > 0 && input)
            input.forceActiveFocus(Qt.PopupFocusReason);
        else
            (destructive && cancelButton.visible ? cancelButton : confirmButton).forceActiveFocus(Qt.PopupFocusReason);
    }

    scrim: 0.35
    closeOnOutsideClick: false
    Keys.onEscapePressed: reject()

    Item {
        id: panel

        anchors.centerIn: parent
        width: Math.min(root.preferredWidth, root.width - 2 * Theme.spaceMd)
        height: Math.min(layout.implicitHeight + 2 * Theme.spaceLg, root.height - 2 * Theme.spaceMd)
        scale: root.open || Theme.reducedMotion ? 1 : 0.96

        Accessible.role: Accessible.Dialog
        Accessible.name: root.title

        Behavior on scale {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }

        MouseArea {
            anchors.fill: parent
        }

        GlassSurface {
            anchors.fill: parent
            radius: Theme.radiusXl
            elevation: 3
        }

        ColumnLayout {
            id: layout

            anchors.fill: parent
            anchors.margins: Theme.spaceLg
            spacing: Theme.spaceMd

            NexusLabel {
                Layout.fillWidth: true
                visible: root.title.length > 0
                role: NexusLabel.Role.Heading
                text: root.title
            }

            NexusLabel {
                Layout.fillWidth: true
                visible: root.text.length > 0
                text: root.text
            }

            ColumnLayout {
                id: body

                Layout.fillWidth: true
                visible: children.length > 0
                spacing: Theme.spaceMd
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                Item {
                    Layout.fillWidth: true
                }

                NexusButton {
                    id: cancelButton

                    objectName: "dialogCancel"
                    visible: root.cancelText.length > 0
                    text: root.cancelText
                    onClicked: root.reject()
                }

                NexusButton {
                    id: confirmButton

                    objectName: "dialogConfirm"
                    kind: root.destructive ? NexusButton.Kind.Danger : NexusButton.Kind.Primary
                    enabled: root.confirmEnabled
                    text: root.confirmText
                    onClicked: root.accept()
                }
            }
        }
    }
}
