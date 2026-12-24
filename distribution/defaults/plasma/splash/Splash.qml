// Shown between login and desktop. Copyright 2026 NEXUS OS contributors.
// Licence: GPL-3.0-or-later
import QtQuick

Rectangle {
    id: root

    // Set by ksplashqml, from 1 to 6 as parts of the session start.
    property int stage

    color: "#0a1019"

    // The wallpaper of the login screen and the dark desktop.
    Image {
        anchors.fill: parent
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        opacity: status === Image.Ready ? 1 : 0
        source: "file:///usr/share/wallpapers/Nexus/contents/images_dark/3840x2160.png"
        sourceSize.width: root.width

        Behavior on opacity {
            NumberAnimation {
                duration: 420
                easing.type: Easing.OutCubic
            }
        }
    }

    Image {
        id: logo

        anchors.centerIn: parent
        anchors.verticalCenterOffset: -height / 4
        height: 160
        source: "images/logo.svg"
        sourceSize: Qt.size(height, height)
        width: height
    }

    Rectangle {
        id: track

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: logo.bottom
        anchors.topMargin: 40
        color: "#2ee6fffb"
        height: 4
        radius: 2
        width: 240

        Rectangle {
            color: "#56cfc4"
            height: parent.height
            radius: parent.radius
            width: parent.width * Math.min(root.stage, 6) / 6

            Behavior on width {
                NumberAnimation {
                    duration: 420
                    easing.type: Easing.OutCubic
                }
            }
        }
    }
}
