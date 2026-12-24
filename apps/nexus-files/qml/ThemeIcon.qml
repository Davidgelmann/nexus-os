import QtQuick

// Coloured icon from the desktop's icon theme. Stands in for NexusIcon of
// Nexus.ShellKit, which sets a read-only property and cannot be loaded.
Image {
    property string name
    property int size: 24

    width: size
    height: size
    sourceSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio), Math.ceil(size * Screen.devicePixelRatio))
    source: name === "" ? "" : "image://icon/" + encodeURIComponent(name)
    fillMode: Image.PreserveAspectFit
    Accessible.ignored: true
}
