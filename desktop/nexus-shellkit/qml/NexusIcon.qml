import QtQuick
import Nexus.UI

// Icon from the desktop's icon theme, by name or absolute path.
Image {
    id: root

    property string name
    property int size: 24

    width: size
    height: size
    sourceSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio), Math.ceil(size * Screen.devicePixelRatio))
    source: name === "" ? "" : "image://icon/" + encodeURIComponent(name) + (Theme.dark ? "?dark" : "")
    fillMode: Image.PreserveAspectFit
    smooth: true
    Accessible.ignored: true
}
