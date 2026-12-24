import QtQuick
import Nexus.UI

// Icon of a file. A picture shows its thumbnail once it is there.
Item {
    id: root

    property string iconName
    property int iconSize: 48
    property bool link: false
    property bool picture: false
    property url source
    property string version

    ThemeIcon {
        id: icon

        anchors.centerIn: parent
        name: root.iconName
        size: root.iconSize
        opacity: thumbnail.ready ? 0 : 1

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }
    }

    Thumbnail {
        id: thumbnail

        anchors.fill: parent
        source: root.picture ? root.source : ""
        version: root.version
        opacity: ready ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }
    }

    ThemeIcon {
        anchors.right: icon.right
        anchors.bottom: icon.bottom
        visible: root.link
        name: "emblem-symbolic-link"
        size: root.iconSize >= 48 ? 20 : 12
    }
}
