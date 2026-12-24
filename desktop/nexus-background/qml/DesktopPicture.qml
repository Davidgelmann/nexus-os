pragma ComponentBehavior: Bound

import QtQuick
import Nexus.UI

// Shows the user's picture over the NEXUS wallpaper and fades between
// pictures. A picture that cannot be read leaves the NEXUS wallpaper.
Item {
    id: root

    // Empty shows the NEXUS wallpaper.
    property url source

    // Nothing is loaded before the size is known, because the size decides how
    // large the picture is decoded.
    readonly property url wanted: width > 0 && height > 0 ? source : ""
    // The picture on top, or null for the NEXUS wallpaper.
    property Image current: null
    property Image next: null
    // Whole pixels of the screen.
    readonly property size pixels: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
    readonly property bool settled: !fadeIn.running && !fadeOut.running && !next

    signal failed

    function load(): void {
        fadeIn.complete();
        fadeOut.complete();
        if (next)
            next.source = "";
        next = null;
        if (wanted.toString() === "") {
            showWallpaper();
        } else if (!PictureLimit.allows(wanted, pixels)) {
            showWallpaper();
            failed();
        } else if (!current || current.source.toString() !== wanted.toString()) {
            next = current === first ? second : first;
            next.source = wanted;
        }
    }

    function showWallpaper(): void {
        if (current) {
            fadeOut.target = current;
            fadeOut.start();
        }
    }

    function handleStatus(layer: Image): void {
        if (layer === current && layer.status === Image.Error) {
            // It is read again when the screen changes its size, and the file
            // can be gone by then.
            fadeIn.complete();
            fadeOut.stop();
            current = null;
            layer.opacity = 0;
            layer.source = "";
            return;
        }
        if (layer !== next)
            return;
        if (layer.status === Image.Ready) {
            first.z = layer === first ? 1 : 0;
            second.z = layer === second ? 1 : 0;
            next = null;
            fadeIn.previous = current;
            current = layer;
            fadeIn.target = layer;
            fadeIn.start();
        } else if (layer.status === Image.Error) {
            next = null;
            layer.source = "";
            showWallpaper();
            failed();
        }
    }

    onWantedChanged: load()

    component Layer: Image {
        id: layer

        anchors.fill: parent
        opacity: 0
        visible: opacity > 0
        asynchronous: true
        // Pictures are large and shown once, so do not keep them in memory.
        cache: false
        retainWhileLoading: true
        fillMode: Image.PreserveAspectCrop
        sourceSize: root.pixels
        Accessible.ignored: true
        onStatusChanged: root.handleStatus(layer)
    }

    Wallpaper {
        anchors.fill: parent
        active: !root.current || root.current.opacity < 1
    }

    Layer {
        id: first
    }

    Layer {
        id: second
    }

    NumberAnimation {
        id: fadeIn

        property Image previous: null

        property: "opacity"
        from: 0
        to: 1
        duration: 3 * Theme.durationNormal
        easing.type: Easing.InOutQuad
        onFinished: {
            if (previous) {
                previous.opacity = 0;
                previous.source = "";
                previous = null;
            }
        }
    }

    NumberAnimation {
        id: fadeOut

        property: "opacity"
        to: 0
        duration: 3 * Theme.durationNormal
        easing.type: Easing.InOutQuad
        onFinished: {
            root.current.source = "";
            root.current = null;
        }
    }
}
