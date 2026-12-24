pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// Window with page navigation in a pane of glass at the side, or on top in a
// narrow window. `pages` is a list of { id, label, symbol } objects. Children
// are the pages, in the same order. `--page ID` and Ctrl+1 to Ctrl+9 open one.
AppWindow {
    id: root

    required property var pages
    property string currentPage: pages[0].id
    // Shown above the navigation, for example the program's name.
    property string heading
    property int sidebarWidth: 232
    default property alias pageItems: stack.pages

    readonly property bool compact: width < 720

    function showPage(id: string): void {
        if (pages.some(page => page.id === id))
            currentPage = id;
        else
            console.warn("Unknown page:", id);
    }

    function openRequestedPage(): void {
        if (LaunchRequest.page.length > 0)
            showPage(LaunchRequest.page);
    }

    // Otherwise key presses could still go to a control on the hidden page.
    onCurrentPageChanged: navigation.focusItem(currentPage)
    Component.onCompleted: openRequestedPage()

    Connections {
        target: LaunchRequest

        function onActivated(): void {
            root.openRequestedPage();
        }
    }

    Repeater {
        model: Math.min(9, root.pages.length)

        Item {
            id: shortcutHolder

            required property int index

            Shortcut {
                enabled: !root.modal
                sequence: "Ctrl+" + (shortcutHolder.index + 1)
                onActivated: root.showPage(root.pages[shortcutHolder.index].id)
            }
        }
    }

    GridLayout {
        anchors.fill: parent
        columns: root.compact ? 1 : 2
        rowSpacing: 0
        columnSpacing: 0

        GlassSurface {
            Layout.margins: root.compact ? Theme.spaceSm : Theme.spaceMd
            Layout.rightMargin: root.compact ? Theme.spaceSm : 0
            Layout.bottomMargin: root.compact ? 0 : Theme.spaceMd
            Layout.fillHeight: !root.compact
            Layout.fillWidth: root.compact
            Layout.preferredWidth: root.compact ? -1 : root.sidebarWidth
            Layout.preferredHeight: root.compact ? navigation.implicitHeight + 2 * Theme.spaceSm : -1
            radius: root.compact ? Theme.radiusMd + Theme.spaceSm : Theme.radiusXl
            elevation: 2

            NexusLabel {
                id: headingLabel

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.spaceLg
                anchors.leftMargin: 2 * Theme.spaceMd
                visible: !root.compact && text.length > 0
                role: NexusLabel.Role.Heading
                text: root.heading
            }

            Flickable {
                id: navigationScroll

                // Keeps the entry with keyboard focus in view.
                readonly property Item focusItem: root.activeFocusItem

                onFocusItemChanged: {
                    const item = focusItem;
                    if (!(item instanceof NavigationItem) || !navigation.contains(navigation.mapFromItem(item, 1, 1)))
                        return;
                    const place = item.mapToItem(contentItem, 0, 0);
                    contentX = Math.max(0, Math.min(place.x, Math.max(contentX, place.x + item.width - width)));
                    contentY = Math.max(0, Math.min(place.y, Math.max(contentY, place.y + item.height - height)));
                }

                anchors.fill: parent
                anchors.margins: root.compact ? Theme.spaceSm : Theme.spaceMd
                anchors.topMargin: root.compact ? Theme.spaceSm : headingLabel.visible ? headingLabel.height + 2 * Theme.spaceLg : Theme.spaceMd
                contentWidth: navigation.width
                contentHeight: navigation.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: contentWidth > width || contentHeight > height
                T.ScrollBar.vertical: NexusScrollBar {}

                NavigationBar {
                    id: navigation

                    objectName: "navigation"
                    width: root.compact ? Math.max(implicitWidth, navigationScroll.width) : navigationScroll.width
                    focus: true
                    compact: root.compact
                    items: root.pages
                    currentId: root.currentPage
                    onActivated: id => root.showPage(id)
                }
            }
        }

        NexusPageStack {
            id: stack

            objectName: "pages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            horizontal: root.compact
            currentIndex: root.pages.findIndex(page => page.id === root.currentPage)
        }
    }
}
