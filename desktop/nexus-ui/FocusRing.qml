import QtQuick

// Keyboard focus outline. Place it inside a control and bind `shown`.
Rectangle {
    id: root

    property bool shown: false

    anchors.fill: parent
    anchors.margins: -3
    visible: shown
    color: "transparent"
    radius: Theme.radiusMd + 3
    border.width: 2
    border.color: Theme.colors.focus
}
