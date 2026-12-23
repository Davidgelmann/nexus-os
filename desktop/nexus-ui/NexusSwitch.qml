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

        Rectangle {
            x: root.checked ? parent.width - width - 4 : 4
            y: 4
            width: 16
            height: 16
            radius: 8
            color: root.checked ? Theme.colors.onAccent : Theme.colors.textSecondary

            Behavior on x {
                NumberAnimation {
                    duration: Theme.durationFast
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
