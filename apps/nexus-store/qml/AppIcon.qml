import QtQuick

// Icon of an application, by theme name or absolute path. The provider comes
// from Nexus.ShellKit, whose NexusIcon can not be loaded with Qt 6.10.
Image {
    property string name
    property int size: 24

    width: size
    height: size
    sourceSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio), Math.ceil(size * Screen.devicePixelRatio))
    source: name.length > 0 ? "image://icon/" + encodeURIComponent(name) : "image://icon/application-x-executable"
    fillMode: Image.PreserveAspectFit
    smooth: true
    Accessible.ignored: true
}
