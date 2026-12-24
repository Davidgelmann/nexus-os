import QtQuick

// Widths of the columns after the name. Narrow lists drop some of them.
QtObject {
    property real available: 0

    readonly property int modified: available >= 520 ? 168 : 0
    readonly property int type: available >= 700 ? 160 : 0
    readonly property int size: available >= 340 ? 76 : 0
}
