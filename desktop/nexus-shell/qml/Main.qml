import QtQuick
import QtQuick.Layouts
import Nexus.UI

Window {
    id: root

    readonly property var pages: [
        {
            id: "home",
            label: qsTr("Home")
        },
        {
            id: "appearance",
            label: qsTr("Appearance")
        },
        {
            id: "system",
            label: qsTr("System")
        }
    ]
    property string currentPage: "home"
    readonly property bool compact: width < 680

    function showPage(id: string): void {
        if (pages.some(page => page.id === id))
            currentPage = id;
        else
            console.warn("Unknown page:", id);
    }

    // A shortcut can hide the page that has focus. Without this, key presses
    // would still change controls on the hidden page.
    onCurrentPageChanged: {
        if (!navigation.activeFocus)
            navigation.focusCurrent();
    }

    width: 1080
    height: 720
    minimumWidth: 400
    minimumHeight: 420
    visible: true
    title: qsTr("NEXUS Shell (prototype)")
    color: Theme.colors.background

    Binding {
        target: Theme
        property: "mode"
        value: AppearanceSettings.colorMode
    }

    Binding {
        target: Theme
        property: "reducedMotion"
        value: AppearanceSettings.reducedMotion
    }

    Shortcut {
        sequence: "Ctrl+1"
        onActivated: root.showPage("home")
    }

    Shortcut {
        sequence: "Ctrl+2"
        onActivated: root.showPage("appearance")
    }

    Shortcut {
        sequence: "Ctrl+3"
        onActivated: root.showPage("system")
    }

    GridLayout {
        anchors.fill: parent
        columns: root.compact ? 1 : 2
        rowSpacing: 0
        columnSpacing: 0

        Rectangle {
            Layout.fillHeight: !root.compact
            Layout.fillWidth: root.compact
            Layout.preferredWidth: root.compact ? -1 : 220
            Layout.preferredHeight: root.compact ? navigation.implicitHeight + 2 * Theme.spaceSm : -1
            color: Theme.colors.surface

            NexusLabel {
                id: wordmark

                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: Theme.spaceLg
                visible: !root.compact
                role: NexusLabel.Role.Heading
                text: "NEXUS"
                font.letterSpacing: 3
            }

            NavigationBar {
                id: navigation

                objectName: "navigation"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: root.compact ? parent.top : wordmark.bottom
                anchors.margins: root.compact ? Theme.spaceSm : Theme.spaceMd
                anchors.topMargin: root.compact ? Theme.spaceSm : Theme.spaceLg
                focus: true
                compact: root.compact
                items: root.pages
                currentId: root.currentPage
                onActivated: id => root.showPage(id)
            }

            Rectangle {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                width: root.compact ? parent.width : 1
                height: root.compact ? 1 : parent.height
                color: Theme.colors.border
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.pages.findIndex(page => page.id === root.currentPage)

            HomePage {}
            AppearancePage {}
            SystemPage {}
        }
    }
}
