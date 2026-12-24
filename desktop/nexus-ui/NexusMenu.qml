pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// Menu at a point of the window. `entries` is a list of
// { id, label, symbol, shortcut, enabled, checked, danger } objects, where only
// id and label are needed, or { separator: true }.
OverlayItem {
    id: root

    property var entries: []
    property int preferredWidth: 240
    property point origin

    signal triggered(string id)

    // Opens at a point given in the coordinates of `item`.
    function popup(item: Item, x: real, y: real): void {
        attach();
        if (!scene)
            return;
        origin = item.mapToItem(scene.overlay, x, y);
        show();
        moveFocus(-1, 1);
    }

    function moveFocus(from: int, step: int): void {
        for (let i = from + step; i >= 0 && i < repeater.count; i += step) {
            const candidate = repeater.itemAt(i);
            if (candidate?.enabled) {
                candidate.forceActiveFocus(Qt.TabFocusReason);
                return;
            }
        }
    }

    function trigger(id: string): void {
        close();
        triggered(id);
    }

    Item {
        id: panel

        readonly property int inset: 6

        x: Math.max(Theme.spaceSm, Math.min(root.origin.x, root.width - width - Theme.spaceSm))
        y: Math.max(Theme.spaceSm, Math.min(root.origin.y, root.height - height - Theme.spaceSm))
        width: root.preferredWidth
        height: Math.min(column.implicitHeight + 2 * inset, root.height - 2 * Theme.spaceSm)

        Accessible.role: Accessible.PopupMenu

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        GlassSurface {
            anchors.fill: parent
            radius: Theme.radiusLg
            elevation: 2
        }

        Flickable {
            anchors.fill: parent
            anchors.margins: panel.inset
            contentWidth: width
            contentHeight: column.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: contentHeight > height

            Column {
                id: column

                width: parent.width

                Repeater {
                    id: repeater

                    model: root.entries

                    T.AbstractButton {
                        id: entry

                        required property var modelData
                        required property int index
                        readonly property bool separator: modelData.separator === true
                        readonly property color contentColor: modelData.danger === true ? Theme.colors.danger : Theme.colors.textPrimary

                        width: column.width
                        height: separator ? 9 : 34
                        enabled: !separator && modelData.enabled !== false
                        opacity: enabled || separator ? 1 : 0.45
                        text: modelData.label ?? ""
                        focusPolicy: Qt.StrongFocus
                        onClicked: root.trigger(modelData.id)
                        onHoveredChanged: {
                            if (hovered)
                                forceActiveFocus(Qt.MouseFocusReason);
                        }

                        Accessible.role: separator ? Accessible.Separator : Accessible.MenuItem
                        Accessible.name: text
                        Accessible.checkable: modelData.checked !== undefined
                        Accessible.checked: modelData.checked === true
                        Accessible.onPressAction: click()

                        Keys.onUpPressed: root.moveFocus(index, -1)
                        Keys.onDownPressed: root.moveFocus(index, 1)
                        Keys.onReturnPressed: click()
                        Keys.onEnterPressed: click()

                        background: Item {
                            Rectangle {
                                anchors.fill: parent
                                visible: !entry.separator
                                radius: Theme.radiusMd
                                color: entry.activeFocus ? Theme.colors.accentSubtle : "transparent"
                            }

                            Rectangle {
                                anchors.centerIn: parent
                                visible: entry.separator
                                width: parent.width - 2 * Theme.spaceSm
                                height: 1
                                color: Theme.colors.border
                            }
                        }

                        contentItem: Item {
                            visible: !entry.separator

                            NexusSymbol {
                                id: entrySymbol

                                x: 10
                                anchors.verticalCenter: parent.verticalCenter
                                name: entry.modelData.checked === true ? "checkmark-symbolic" : entry.modelData.symbol ?? ""
                                size: 16
                                color: entry.contentColor
                            }

                            Text {
                                anchors.left: entrySymbol.right
                                anchors.leftMargin: 10
                                anchors.right: hint.left
                                anchors.verticalCenter: parent.verticalCenter
                                text: entry.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                                color: entry.contentColor
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                            }

                            Text {
                                id: hint

                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                text: entry.modelData.shortcut ?? ""
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                color: Theme.colors.textSecondary
                                textFormat: Text.PlainText
                            }
                        }
                    }
                }
            }
        }
    }
}
