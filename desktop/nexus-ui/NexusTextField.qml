import QtQuick
import QtQuick.Templates as T

// Single line of text. `invalid` marks a value that cannot be used.
T.TextField {
    id: root

    property bool invalid: false
    // Symbol at the start, for example a magnifying glass.
    property string symbol

    implicitWidth: 240
    implicitHeight: Theme.controlHeight
    leftPadding: symbol.length > 0 ? 2 * Theme.spaceMd + 8 : 12
    rightPadding: 12
    verticalAlignment: TextInput.AlignVCenter
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    color: Theme.colors.textPrimary
    placeholderTextColor: Theme.colors.textSecondary
    selectionColor: Theme.colors.accent
    selectedTextColor: Theme.colors.onAccent
    selectByMouse: true
    opacity: enabled ? 1 : 0.45

    Accessible.name: placeholderText

    background: Rectangle {
        radius: Theme.radiusMd
        color: Qt.alpha(Theme.colors.background, 0.6)
        border.width: root.activeFocus || root.invalid ? 2 : 1
        border.color: root.invalid ? Theme.colors.danger : root.activeFocus ? Theme.colors.focus : Theme.colors.controlBorder
    }

    NexusSymbol {
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        visible: root.symbol.length > 0
        name: root.symbol
        size: 18
        color: Theme.colors.textSecondary
    }

    Text {
        anchors.fill: parent
        anchors.leftMargin: root.leftPadding
        anchors.rightMargin: root.rightPadding
        visible: root.length === 0 && root.preeditText.length === 0
        text: root.placeholderText
        font: root.font
        color: root.placeholderTextColor
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
        Accessible.ignored: true
    }
}
