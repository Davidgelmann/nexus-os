pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Nexus.UI

// Row of tabs in a pane of glass. `tabs` is the model of tabs with the role
// `tabId`, and `titleOf` returns the page of one, which has a title.
GlassSurface {
    id: root

    required property var tabs
    required property int currentIndex
    // Finds the TerminalPage of a tab.
    required property var pages

    readonly property int tabCount: repeater.count
    readonly property int minimumTabWidth: 112
    readonly property int maximumTabWidth: 240
    readonly property real tabWidth: Math.max(minimumTabWidth, Math.min(maximumTabWidth, Math.floor((width - 2 * Theme.spaceXs - buttons.width - Theme.spaceXs - (tabCount - 1) * row.spacing) / Math.max(1, tabCount))))

    signal activated(int index)
    signal closeRequested(int index)
    signal newRequested
    signal menuRequested(Item button)

    function showCurrent(): void {
        const place = currentIndex * (tabWidth + row.spacing);
        const goal = Math.max(0, Math.min(place, Math.max(scroll.contentX, place + tabWidth - scroll.width)));
        if (goal !== scroll.contentX) {
            travel.to = goal;
            travel.restart();
        }
    }

    onCurrentIndexChanged: Qt.callLater(showCurrent)
    onTabWidthChanged: Qt.callLater(showCurrent)

    implicitHeight: Theme.controlHeight + 2 * Theme.spaceXs
    radius: Theme.radiusLg
    elevation: 1

    Flickable {
        id: scroll

        anchors.left: parent.left
        anchors.leftMargin: Theme.spaceXs
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(row.width, root.width - 3 * Theme.spaceXs - buttons.width)
        height: Theme.controlHeight
        contentWidth: row.width
        boundsBehavior: Flickable.StopAtBounds
        clip: contentWidth > width

        NumberAnimation {
            id: travel

            target: scroll
            property: "contentX"
            duration: Theme.durationNormal
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }

        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => {
                const distance = event.angleDelta.x !== 0 ? event.angleDelta.x : event.angleDelta.y;
                scroll.contentX = Math.max(0, Math.min(scroll.contentWidth - scroll.width, scroll.contentX - distance / 2));
            }
        }

        SelectionPill {
            objectName: "tabPill"
            tint: Theme.colors.accentSubtle
            solidColor: Theme.colors.accentSubtle
            target: repeater.count > 0 ? repeater.itemAt(root.currentIndex) : null
        }

        Row {
            id: row

            height: parent.height
            spacing: Theme.spaceXs

            Accessible.role: Accessible.PageTabList
            Accessible.name: qsTr("Tabs")

            Repeater {
                id: repeater

                model: root.tabs

                T.AbstractButton {
                    id: tab

                    required property int index
                    required property int tabId
                    readonly property bool current: index === root.currentIndex
                    readonly property TerminalPage page: root.pages[tabId] ?? null

                    objectName: "tab" + index
                    width: root.tabWidth
                    height: row.height
                    focusPolicy: Qt.TabFocus
                    text: page?.title ?? ""
                    onClicked: root.activated(index)

                    Accessible.role: Accessible.PageTab
                    Accessible.name: text
                    Accessible.selected: current
                    Accessible.onPressAction: click()

                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                    Keys.onLeftPressed: root.activated(Math.max(0, index - 1))
                    Keys.onRightPressed: root.activated(Math.min(root.tabCount - 1, index + 1))
                    Keys.onDeletePressed: root.closeRequested(index)

                    // A new tab grows into its place.
                    NumberAnimation on opacity {
                        from: 0
                        to: 1
                        duration: Theme.durationNormal
                    }

                    TapHandler {
                        acceptedButtons: Qt.MiddleButton
                        onTapped: root.closeRequested(tab.index)
                    }

                    background: Rectangle {
                        radius: Theme.radiusMd
                        color: Qt.alpha(Theme.colors.surfaceHover, tab.hovered && !tab.current ? 0.7 : 0)

                        Behavior on color {
                            ColorAnimation {
                                duration: Theme.durationFast
                            }
                        }

                        FocusRing {
                            anchors.margins: 1
                            radius: Theme.radiusMd - 1
                            shown: tab.visualFocus
                        }
                    }

                    contentItem: Item {
                        NexusSymbol {
                            id: state

                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            // Leaves the room to the title in a narrow tab.
                            visible: tab.width >= 150 || tab.page?.failed === true || tab.page?.attention === true
                            size: 16
                            name: tab.page?.failed ? "dialog-warning-symbolic" : tab.page?.attention ? "notifications-symbolic" : "utilities-terminal-symbolic"
                            color: tab.page?.failed ? Theme.colors.danger : tab.current || tab.page?.attention ? Theme.colors.accent : Theme.colors.textSecondary
                        }

                        Text {
                            anchors.left: state.visible ? state.right : parent.left
                            anchors.leftMargin: state.visible ? Theme.spaceSm : 12
                            anchors.right: closeButton.left
                            anchors.rightMargin: 2
                            anchors.verticalCenter: parent.verticalCenter
                            text: tab.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            font.weight: tab.current ? Font.DemiBold : Font.Normal
                            color: Theme.colors.textPrimary
                            // The end of a title is usually the folder.
                            elide: Text.ElideMiddle
                            textFormat: Text.PlainText
                        }

                        NexusIconButton {
                            id: closeButton

                            objectName: "closeTab" + tab.index
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28
                            height: 28
                            symbolSize: 14
                            focusPolicy: Qt.NoFocus
                            opacity: tab.current || tab.hovered || hovered ? 1 : 0.55
                            symbol: "window-close-symbolic"
                            text: qsTr("Close tab")
                            onClicked: root.closeRequested(tab.index)
                        }
                    }
                }
            }
        }
    }

    Row {
        id: buttons

        x: Math.min(scroll.x + scroll.width + Theme.spaceXs, root.width - width - Theme.spaceXs)
        anchors.verticalCenter: parent.verticalCenter

        Behavior on x {
            NumberAnimation {
                duration: Theme.durationNormal
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }

        NexusIconButton {
            objectName: "newTab"
            symbol: "list-add-symbolic"
            text: qsTr("New tab")
            focusPolicy: Qt.TabFocus
            onClicked: root.newRequested()
        }

        NexusIconButton {
            id: menuButton

            objectName: "mainMenu"
            symbol: "application-menu-symbolic"
            text: qsTr("Menu")
            focusPolicy: Qt.TabFocus
            onClicked: root.menuRequested(menuButton)
        }
    }
}
