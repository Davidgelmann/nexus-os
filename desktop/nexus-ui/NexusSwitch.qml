import QtQuick
import QtQuick.Templates as T

T.Switch {
    id: root

    // Qt changes `checked` for an assistive tool without emitting `toggled`, so
    // the owner would never learn about it.
    function toggleByUser(): void {
        toggle();
        toggled();
    }

    Accessible.onPressAction: toggleByUser()
    Accessible.onToggleAction: toggleByUser()

    implicitWidth: contentItem.implicitWidth + indicator.width + Theme.spaceMd
    implicitHeight: Math.max(Theme.controlHeight, contentItem.implicitHeight)
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody

    indicator: Rectangle {
        x: root.width - width
        y: (root.height - height) / 2
        width: 44
        height: 24
        radius: height / 2
        color: root.checked ? Theme.colors.accent : Theme.colors.surfaceHover
        border.width: root.checked ? 0 : 1
        border.color: Theme.colors.controlBorder

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationNormal
            }
        }

        // The knob grows towards the other side while it is pressed.
        Rectangle {
            id: knob

            readonly property int inset: 4
            readonly property bool pressed: root.pressed

            function settle(animated: bool): void {
                const length = height + (pressed && !Theme.reducedMotion ? 5 : 0);
                const near = root.checked ? parent.width - inset - length : inset;
                span.moveTo(near, near + length, animated);
            }

            objectName: "knob"
            x: span.near
            y: inset
            width: span.far - span.near
            height: 16
            radius: height / 2
            color: root.checked ? Theme.colors.onAccent : Theme.colors.textSecondary

            onPressedChanged: settle(true)
            Component.onCompleted: settle(false)

            Behavior on color {
                ColorAnimation {
                    duration: Theme.durationNormal
                }
            }

            LiquidSpan {
                id: span
            }

            Connections {
                target: root

                function onCheckedChanged(): void {
                    knob.settle(true);
                }
            }
        }

        FocusRing {
            shown: root.visualFocus
            radius: height / 2
        }
    }

    contentItem: Text {
        rightPadding: root.indicator.width + Theme.spaceMd
        text: root.text
        font: root.font
        color: Theme.colors.textPrimary
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }
}
