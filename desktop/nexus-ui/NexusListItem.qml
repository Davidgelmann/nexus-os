import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// Row of a list: symbol or picture, title, supporting text and controls at the
// end. Children become the controls. Set `flat` for a row that only holds
// controls and does nothing itself when clicked.
T.AbstractButton {
    id: root

    property string subtitle
    property string symbol
    property color symbolColor: Theme.colors.textPrimary
    // Coloured picture instead of a symbol.
    property url picture
    property bool current: false
    property bool flat: false
    default property alias trailing: controls.data

    implicitWidth: 240
    implicitHeight: Math.max(Theme.controlHeight + Theme.spaceSm, layout.implicitHeight + Theme.spaceMd)
    hoverEnabled: !flat
    focusPolicy: flat ? Qt.NoFocus : Qt.StrongFocus
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody

    Accessible.role: flat ? Accessible.Grouping : Accessible.ListItem
    Accessible.name: subtitle.length > 0 ? text + ", " + subtitle : text
    Accessible.selected: current
    Accessible.onPressAction: {
        if (!flat)
            click();
    }

    Keys.onReturnPressed: event => {
        if (flat)
            event.accepted = false;
        else
            click();
    }
    Keys.onEnterPressed: event => {
        if (flat)
            event.accepted = false;
        else
            click();
    }

    background: Rectangle {
        radius: Theme.radiusMd
        color: root.current ? Theme.colors.accentSubtle : Qt.alpha(Theme.colors.surfaceHover, root.hovered && !root.flat ? 0.7 : 0)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }

        FocusRing {
            shown: root.visualFocus
        }
    }

    contentItem: Item {
        RowLayout {
            id: layout

            anchors.fill: parent
            anchors.leftMargin: root.flat ? 0 : 12
            anchors.rightMargin: root.flat ? 0 : 12
            spacing: 12

            NexusSymbol {
                visible: root.symbol.length > 0
                name: root.symbol
                size: 22
                color: root.current ? Theme.colors.accent : root.symbolColor
            }

            Image {
                visible: root.picture.toString().length > 0
                source: root.picture
                sourceSize: Qt.size(64, 64)
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    Layout.fillWidth: true
                    text: root.text
                    font: root.font
                    color: Theme.colors.textPrimary
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Text {
                    Layout.fillWidth: true
                    visible: root.subtitle.length > 0
                    text: root.subtitle
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    color: Theme.colors.textSecondary
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
            }

            RowLayout {
                id: controls

                spacing: Theme.spaceSm
            }
        }
    }
}
