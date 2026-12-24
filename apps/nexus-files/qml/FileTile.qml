import QtQuick
import Nexus.UI

// A file in the grid.
FileItem {
    id: root

    FileIcon {
        id: icon

        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.spaceSm
        width: Math.min(96, parent.width - 2 * Theme.spaceSm)
        height: 72
        iconName: root.iconName
        iconSize: 64
        link: root.link
        picture: root.picture
        source: root.url
        version: root.version
    }

    Text {
        anchors.top: icon.bottom
        anchors.topMargin: 6
        x: 6
        width: parent.width - 12
        text: root.name
        font.family: Theme.fontFamily
        font.pixelSize: 13
        color: Theme.colors.textPrimary
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
        textFormat: Text.PlainText
        Accessible.ignored: true
    }
}
