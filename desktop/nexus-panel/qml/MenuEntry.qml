import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// One row of a MenuPopup, or a line when the entry is a separator.
T.AbstractButton {
    id: root

    required property var entry
    // Keeps the labels aligned when some entries have an icon.
    property bool showIcon: false
    property bool muted: false
    property bool caption: false
    readonly property bool separator: entry.separator ?? false
    readonly property string glyph: entry.checked ? (entry.check === "radio" ? "radio" : "check") : (entry.glyph ?? "")

    // The mouse moved here.
    signal highlighted

    implicitHeight: separator ? Theme.spaceSm + 1 : 34
    text: entry.label ?? ""
    enabled: !separator && (entry.enabled ?? true)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    leftPadding: Theme.spaceSm + 2
    rightPadding: Theme.spaceSm + 2

    Accessible.role: separator ? Accessible.Separator : Accessible.MenuItem
    Accessible.name: text
    Accessible.checkable: (entry.check ?? "") !== ""
    Accessible.checked: entry.checked ?? false
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    onHoveredChanged: {
        if (hovered && enabled)
            highlighted();
    }

    background: Item {
        Rectangle {
            anchors.fill: parent
            visible: !root.separator
            radius: Theme.radiusMd - 1
            color: Qt.alpha(Theme.colors.textPrimary, !root.enabled ? 0 : root.down ? 0.16 : root.activeFocus || root.hovered ? 0.08 : 0)

            Behavior on color {
                ColorAnimation {
                    duration: Theme.durationFast
                }
            }

            FocusRing {
                anchors.margins: 0
                radius: parent.radius
                shown: root.visualFocus
            }
        }

        Rectangle {
            visible: root.separator
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.spaceSm
            height: 1
            color: Theme.colors.border
        }
    }

    contentItem: Item {
        visible: !root.separator
        opacity: root.enabled || root.muted ? 1 : 0.45

        Glyph {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.showIcon && root.glyph !== ""
            name: root.glyph
            size: 16
            color: root.entry.checked ? Theme.colors.accent : Theme.colors.textPrimary
        }

        TrayIcon {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.showIcon && root.glyph === "" && root.entry.icon !== undefined
            width: 16
            height: 16
            source: root.entry.icon
            color: Theme.colors.textPrimary
        }

        NexusLabel {
            x: root.showIcon ? 16 + Theme.spaceSm + 2 : 0
            width: parent.width - x - (arrow.visible ? arrow.width + Theme.spaceSm : 0)
            height: parent.height
            text: root.text
            role: root.muted ? NexusLabel.Role.Secondary : NexusLabel.Role.Body
            font.pixelSize: root.caption ? Theme.fontCaption : Theme.fontBody - 1
            font.weight: root.caption ? Font.DemiBold : Font.Normal
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            Accessible.ignored: true
        }

        Glyph {
            id: arrow

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: root.entry.isSubmenu ?? false
            name: "chevron-right"
            size: 14
            color: Theme.colors.textSecondary
        }
    }
}
