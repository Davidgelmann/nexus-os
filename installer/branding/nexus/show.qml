import QtQuick
import calamares.slideshow 1.0

// Shown while files are copied. Texts describe only what this build contains.
Presentation {
    id: presentation

    function onActivate() {
        presentation.currentSlide = 0;
    }
    function onLeave() {
    }

    Image {
        anchors.fill: parent
        z: -1
        source: "images/backdrop.svg"
        sourceSize: Qt.size(1280, 800)
        fillMode: Image.PreserveAspectCrop
    }

    Timer {
        interval: 12000
        running: presentation.activatedInCalamares
        repeat: true
        onTriggered: presentation.goToNextSlide()
    }

    GlassSlide {
        number: 0
        count: 4
        heading: qsTr("Installing NEXUS OS")
        body: qsTr("The system is being copied to your disk. This can take a while. Keep the computer plugged in and leave the installation medium connected.")
    }

    GlassSlide {
        number: 1
        count: 4
        heading: qsTr("Built on Ubuntu LTS")
        body: qsTr("NEXUS OS is based on Ubuntu 26.04 LTS and uses its package archives. It is an independent project and not an official Ubuntu product.")
    }

    GlassSlide {
        number: 2
        count: 4
        heading: qsTr("A desktop based on KDE Plasma")
        body: qsTr("Windows are drawn by KWin on Wayland. The NEXUS desktop builds on these parts step by step.")
    }

    GlassSlide {
        number: 3
        count: 4
        heading: qsTr("This is a development build")
        body: qsTr("Expect rough edges, and keep a backup of everything that matters to you. When the installation is done, restart and sign in with the account you created.")
    }
}
