pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// Choice of a colour mode with a small drawing of a window in that mode. With
// two palettes the drawing is split between them.
T.AbstractButton {
    id: root

    required property list<ThemePalette> palettes
    property bool current: false

    implicitWidth: 120
    implicitHeight: preview.height + Theme.spaceSm + label.implicitHeight + 2 * Theme.spaceSm
    focusPolicy: Qt.StrongFocus

    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: current
    Accessible.onPressAction: click()

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    scale: root.pressed && !Theme.reducedMotion ? 0.97 : 1

    Behavior on scale {
        NumberAnimation {
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeSpring
        }
    }

    background: Rectangle {
        radius: Theme.radiusLg
        color: root.current ? Theme.colors.accentSubtle : Qt.alpha(Theme.colors.surfaceHover, root.hovered ? 0.7 : 0)
        border.width: root.current ? 2 : 1
        border.color: root.current ? Theme.colors.accent : Theme.colors.border

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationNormal
            }
        }

        Behavior on border.color {
            ColorAnimation {
                duration: Theme.durationNormal
            }
        }

        FocusRing {
            shown: root.visualFocus
            radius: Theme.radiusLg + 3
        }
    }

    contentItem: Item {
        Row {
            id: preview

            x: Theme.spaceSm
            y: Theme.spaceSm
            width: parent.width - 2 * Theme.spaceSm
            height: Math.min(96, width * 0.62)

            Repeater {
                model: root.palettes.length

                Rectangle {
                    id: half

                    required property int index
                    readonly property ThemePalette colors: root.palettes[index]
                    readonly property bool first: index === 0
                    readonly property bool last: index === root.palettes.length - 1

                    width: preview.width / root.palettes.length
                    height: preview.height
                    topLeftRadius: first ? Theme.radiusMd : 0
                    bottomLeftRadius: first ? Theme.radiusMd : 0
                    topRightRadius: last ? Theme.radiusMd : 0
                    bottomRightRadius: last ? Theme.radiusMd : 0
                    gradient: Gradient {
                        GradientStop {
                            position: 0
                            color: half.colors.wallpaperSecondary
                        }
                        GradientStop {
                            position: 1
                            color: half.colors.wallpaperPrimary
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        anchors.topMargin: parent.height * 0.22
                        anchors.leftMargin: half.first ? parent.width * 0.16 : 0
                        anchors.rightMargin: half.last ? parent.width * 0.16 : 0
                        anchors.bottomMargin: parent.height * 0.16
                        topLeftRadius: half.first ? Theme.radiusSm : 0
                        bottomLeftRadius: half.first ? Theme.radiusSm : 0
                        topRightRadius: half.last ? Theme.radiusSm : 0
                        bottomRightRadius: half.last ? Theme.radiusSm : 0
                        color: half.colors.surface

                        Column {
                            anchors.fill: parent
                            anchors.margins: Theme.spaceSm
                            spacing: 5

                            Rectangle {
                                width: parent.width * 0.55
                                height: 5
                                radius: 2.5
                                color: half.colors.accent
                            }

                            Rectangle {
                                width: parent.width * 0.9
                                height: 4
                                radius: 2
                                color: half.colors.controlBorder
                            }

                            Rectangle {
                                width: parent.width * 0.7
                                height: 4
                                radius: 2
                                color: half.colors.controlBorder
                            }
                        }
                    }
                }
            }
        }

        Text {
            id: label

            anchors.top: preview.bottom
            anchors.topMargin: Theme.spaceSm
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            color: root.current ? Theme.colors.accent : Theme.colors.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            font.weight: root.current ? Font.DemiBold : Font.Normal
            textFormat: Text.PlainText
            elide: Text.ElideRight
        }
    }
}
