pragma Singleton

import QtQuick
import Nexus.UI

// Sizes that the panel and its popups share, and which button the mouse is on.
QtObject {
    id: root

    readonly property int gap: Theme.spaceSm
    readonly property int barHeight: 38
    // Kept free of windows.
    readonly property int reserved: gap + barHeight + Theme.spaceXs
    readonly property int glyphSize: 18

    property Item hovered: null
    property string hoveredText

    function hover(item: Item, text: string): void {
        hovered = item;
        hoveredText = text;
    }

    function unhover(item: Item): void {
        if (hovered === item)
            hovered = null;
    }
}
