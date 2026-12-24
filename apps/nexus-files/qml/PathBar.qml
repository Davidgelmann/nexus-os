pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// The path as a row of buttons. A click beside them or edit() turns it into a
// field for typing.
Item {
    id: root

    required property Navigation navigation
    readonly property bool editing: field.visible

    // Typing ended. The owner moves the focus back to the files.
    signal finished

    function edit(): void {
        field.text = navigation.location;
        field.invalid = false;
        field.visible = true;
        field.forceActiveFocus(Qt.ShortcutFocusReason);
        field.selectAll();
    }

    implicitHeight: Theme.controlHeight
    implicitWidth: 200

    Rectangle {
        anchors.fill: parent
        visible: !root.editing
        radius: Theme.radiusMd
        color: Qt.alpha(Theme.colors.background, space.containsMouse ? 0.75 : 0.5)
        border.width: 1
        border.color: Theme.colors.border

        Behavior on color {
            ColorAnimation {
                duration: Theme.durationFast
            }
        }
    }

    MouseArea {
        id: space

        anchors.fill: parent
        enabled: !root.editing
        hoverEnabled: true
        cursorShape: Qt.IBeamCursor
        onClicked: root.edit()
    }

    Flickable {
        id: scroll

        // The end of the path matters most.
        function showEnd(): void {
            contentX = Math.max(0, contentWidth - width);
        }

        x: Theme.spaceXs
        y: Theme.spaceXs
        // The rest is free for the click that starts typing.
        width: Math.min(row.width, parent.width - 2 * Theme.spaceXs)
        height: parent.height - 2 * Theme.spaceXs
        visible: !root.editing
        contentWidth: row.width
        contentHeight: height
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.HorizontalFlick
        clip: contentWidth > width
        onContentWidthChanged: showEnd()
        onWidthChanged: showEnd()

        Behavior on contentX {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }

        Row {
            id: row

            height: scroll.height

            Accessible.role: Accessible.ToolBar
            Accessible.name: qsTr("Path")

            Repeater {
                id: repeater

                model: root.navigation.crumbs

                T.AbstractButton {
                    id: crumb

                    required property var modelData
                    required property int index
                    readonly property bool last: index === repeater.count - 1

                    objectName: "crumb-" + index
                    height: row.height
                    implicitWidth: content.implicitWidth
                    text: modelData.label
                    focusPolicy: Qt.TabFocus
                    onClicked: root.navigation.open(modelData.url)

                    Accessible.name: text
                    Accessible.onPressAction: click()

                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()

                    background: null

                    contentItem: Row {
                        id: content

                        NexusSymbol {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: crumb.index > 0
                            name: "go-next-symbolic"
                            size: 12
                            color: Theme.colors.textSecondary
                        }

                        Rectangle {
                            height: parent.height
                            implicitWidth: label.width + (picture.visible ? picture.width + 6 : 0) + 2 * Theme.spaceSm
                            width: implicitWidth
                            radius: Theme.radiusSm
                            color: Qt.alpha(Theme.colors.surfaceHover, crumb.hovered ? 1 : 0)

                            Behavior on color {
                                ColorAnimation {
                                    duration: Theme.durationFast
                                }
                            }

                            FocusRing {
                                anchors.margins: 0
                                radius: Theme.radiusSm
                                shown: crumb.visualFocus
                            }

                            NexusSymbol {
                                id: picture

                                x: Theme.spaceSm
                                anchors.verticalCenter: parent.verticalCenter
                                visible: name.length > 0
                                name: crumb.modelData.symbol
                                size: 16
                                color: label.color
                            }

                            Text {
                                id: label

                                anchors.right: parent.right
                                anchors.rightMargin: Theme.spaceSm
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, 220)
                                text: crumb.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                                font.weight: crumb.last ? Font.DemiBold : Font.Normal
                                color: crumb.last ? Theme.colors.textPrimary : Theme.colors.textSecondary
                                elide: Text.ElideMiddle
                                textFormat: Text.PlainText
                            }
                        }
                    }
                }
            }
        }
    }

    NexusTextField {
        id: field

        objectName: "pathField"
        anchors.fill: parent
        visible: false
        placeholderText: qsTr("Path of a folder")
        onTextEdited: invalid = false
        onAccepted: {
            if (root.navigation.openText(text, root.navigation.inTrash ? "/" : root.navigation.location)) {
                visible = false;
                root.finished();
            } else {
                invalid = true;
            }
        }
        onActiveFocusChanged: {
            if (!activeFocus)
                visible = false;
        }
        Keys.onEscapePressed: {
            visible = false;
            root.finished();
        }
    }
}
