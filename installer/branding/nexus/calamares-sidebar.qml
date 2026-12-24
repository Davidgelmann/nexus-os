import QtQuick
import QtQuick.Layouts
import io.calamares.core 1.0
import io.calamares.ui 1.0

// Steps of the installation. Only shows progress, the buttons navigate.
Rectangle {
    id: sidebar

    gradient: Gradient {
        GradientStop {
            position: 0
            color: "#eaf3f3"
        }
        GradientStop {
            position: 1
            color: "#edf2f5"
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 12
        anchors.rightMargin: 0
        radius: 16
        color: "#99ffffff"
        border.color: "#ffffff"
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        anchors.rightMargin: 8
        spacing: 4

        Image {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 8
            Layout.preferredWidth: 64
            Layout.preferredHeight: 64
            source: "file:" + Branding.imagePath(Branding.ProductLogo)
            sourceSize: Qt.size(128, 128)
            smooth: true
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 20
            text: Branding.string(Branding.ProductName)
            color: "#12191c"
            font.family: "Inter"
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }

        Repeater {
            model: ViewManager

            Item {
                id: step

                required property int index
                // The model does not announce new texts when the language changes,
                // but the button label does. Reading it refreshes this binding.
                readonly property string label: ViewManager.nextLabel, ViewManager.data(ViewManager.index(index, 0), Qt.DisplayRole)
                readonly property bool current: index === ViewManager.currentStepIndex
                readonly property bool done: index < ViewManager.currentStepIndex

                Layout.fillWidth: true
                Layout.preferredHeight: 40
                Accessible.role: Accessible.ListItem
                Accessible.name: label

                Rectangle {
                    anchors.fill: parent
                    radius: 10
                    color: "#ffffff"
                    border.color: "#d5dcdf"
                    opacity: step.current ? 1 : 0

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 200
                            easing.type: Easing.OutCubic
                        }
                    }
                }

                Rectangle {
                    id: dot

                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10
                    height: 10
                    radius: 5
                    color: step.current || step.done ? "#0b6e69" : "transparent"
                    border.color: step.current || step.done ? "#0b6e69" : "#74838a"
                    border.width: 1.5

                    Behavior on color {
                        ColorAnimation {
                            duration: 200
                        }
                    }
                }

                Text {
                    anchors.left: dot.right
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    text: step.label
                    elide: Text.ElideRight
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 12
                    color: step.current ? "#0b6e69" : step.done ? "#12191c" : "#4d5b61"
                    font.family: "Inter"
                    font.pixelSize: 14
                    font.weight: step.current ? Font.DemiBold : Font.Normal
                }
            }
        }

        Item {
            Layout.fillHeight: true
        }
    }
}
