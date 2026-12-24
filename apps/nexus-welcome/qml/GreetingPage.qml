import QtQuick
import QtQuick.Layouts
import Nexus.UI

// The first step: the name in a capsule of glass and one sentence.
StepPage {
    id: root

    property bool live: false
    property bool installerFound: false

    signal installRequested

    function play(): void {
        wordmark.play();
    }

    padding: 0
    heading: ""
    pane: Qt.rect((width - capsule.width) / 2, bodyTop + capsule.y, capsule.width, capsule.height)
    paneRadius: capsule.height / 2
    Accessible.name: qsTr("Greeting")

    Item {
        id: capsule

        Layout.alignment: Qt.AlignHCenter
        implicitWidth: wordmark.implicitWidth + 2 * (root.width < 500 ? Theme.spaceLg : 2 * Theme.spaceXl)
        implicitHeight: wordmark.implicitHeight + 2 * (root.width < 500 ? Theme.spaceLg : Theme.spaceXl)

        Wordmark {
            id: wordmark

            anchors.centerIn: parent
            letterGap: root.width < 500 ? Theme.spaceSm : Theme.spaceMd
        }
    }

    NexusLabel {
        Layout.fillWidth: true
        Layout.maximumWidth: 420
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Theme.spaceMd
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: Theme.fontHeading
        lineHeight: 1.25
        text: qsTr("Welcome. A few short steps set up the look, the network and your applications.")
    }

    ColumnLayout {
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Theme.spaceSm
        spacing: Theme.spaceMd
        visible: root.live

        NexusLabel {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("You are trying NEXUS OS. It is not installed on this computer yet.")
        }

        NexusButton {
            objectName: "installButton"
            Layout.alignment: Qt.AlignHCenter
            visible: root.installerFound
            symbol: "drive-harddisk-symbolic"
            text: qsTr("Install NEXUS OS")
            onClicked: root.installRequested()
        }
    }
}
