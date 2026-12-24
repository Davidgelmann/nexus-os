import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// Opens an application: its icon with the name below, or beside it when wide.
T.AbstractButton {
    id: root

    property string iconName
    property string description
    property bool wide: false

    implicitWidth: 120
    implicitHeight: layout.implicitHeight + 2 * Theme.spaceMd
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus

    Accessible.name: description.length > 0 ? text + ", " + description : text
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    scale: pressed && !Theme.reducedMotion ? 0.97 : 1

    Behavior on scale {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeSpring
        }
    }

    background: Rectangle {
        radius: Theme.radiusLg
        color: Qt.alpha(Theme.colors.surfaceHover, root.hovered ? 1 : 0.55)

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }

        FocusRing {
            shown: root.visualFocus
            radius: parent.radius + 3
        }
    }

    contentItem: Item {
        GridLayout {
            id: layout

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: Theme.spaceMd
            columns: root.wide ? 2 : 1
            columnSpacing: Theme.spaceMd
            rowSpacing: Theme.spaceSm

            Image {
                readonly property int size: root.wide ? 32 : 48

                Layout.alignment: Qt.AlignCenter
                Layout.preferredWidth: size
                Layout.preferredHeight: size
                // Some themes have only a single colour symbol in the small size.
                sourceSize: Qt.size(48 * Screen.devicePixelRatio, 48 * Screen.devicePixelRatio)
                fillMode: Image.PreserveAspectFit
                smooth: true
                source: root.iconName.length > 0 ? "image://icon/" + encodeURIComponent(root.iconName) : ""
                Accessible.ignored: true
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                NexusLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: root.wide ? Text.AlignLeft : Text.AlignHCenter
                    font.weight: Font.DemiBold
                    text: root.text
                    Accessible.ignored: true
                }

                NexusLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: root.wide ? Text.AlignLeft : Text.AlignHCenter
                    visible: text.length > 0
                    role: NexusLabel.Role.Secondary
                    font.pixelSize: Theme.fontCaption
                    text: root.description
                    Accessible.ignored: true
                }
            }
        }
    }
}
