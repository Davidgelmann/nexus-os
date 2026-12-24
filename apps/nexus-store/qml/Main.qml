import QtQuick
import Nexus.UI
import Nexus.ShellKit
import Nexus.AppKit

SidebarWindow {
    id: root

    property string categoryName
    property string notice

    readonly property StoreView currentView: currentPage === "search" ? searchView : currentPage === "installed" ? installedView : currentPage === "sources" ? null : discoverView
    // Room that the pages leave for messages and jobs.
    readonly property real bottomInset: bottom.height > 0 ? bottom.height + Theme.spaceMd : 0

    function openSearch(): void {
        searchView.openKey = "";
        showPage("search");
        searchPage.focusField();
    }

    function openArguments(): void {
        if (LaunchRequest.arguments.length > 0)
            Store.openRequest(LaunchRequest.arguments[0]);
    }

    title: qsTr("Store")
    heading: qsTr("Store")
    pages: [
        {
            id: "discover",
            label: qsTr("Discover"),
            symbol: "compass-symbolic"
        },
        {
            id: "search",
            label: qsTr("Search"),
            symbol: "search-symbolic"
        },
        {
            id: "installed",
            label: qsTr("Installed"),
            symbol: "checkmark-symbolic"
        },
        {
            id: "sources",
            label: qsTr("Sources"),
            symbol: "package-symbolic"
        }
    ]

    Component.onCompleted: openArguments()

    content: [
        Connections {
            target: LaunchRequest

            function onActivated(): void {
                root.openArguments();
            }
        },
        Connections {
            target: Store

            function onOpenApplication(key: string): void {
                root.showPage("discover");
                discoverView.openApplication(key);
            }

            function onRequestFailed(text: string): void {
                root.notice = text;
            }
        },
        Connections {
            target: AppLauncher

            function onFailed(message: string): void {
                root.notice = message;
            }
        },
        Loader {
            active: Store.flatpak !== null
            sourceComponent: FlatpakBridge {
                source: Store.flatpak
            }
        },
        Shortcut {
            enabled: !root.modal
            sequences: [StandardKey.Find]
            onActivated: root.openSearch()
        },
        Shortcut {
            enabled: !root.modal && (root.currentView?.canGoBack ?? false)
            sequences: [StandardKey.Back, "Escape"]
            onActivated: root.currentView.goBack()
        },
        Item {
            id: bottom

            readonly property int edge: root.compact ? Theme.spaceSm : Theme.spaceMd
            readonly property real start: root.compact ? edge : root.sidebarWidth + 2 * Theme.spaceMd
            readonly property real available: root.width - start - edge

            x: start + (available - width) / 2
            y: root.height - height - edge
            width: Math.min(available, 760)
            height: strip.implicitHeight + (banner.visible ? banner.height + (strip.implicitHeight > 0 ? Theme.spaceSm : 0) : 0)

            MessageBanner {
                id: banner

                objectName: "notice"
                width: parent.width
                height: implicitHeight
                error: true
                text: root.notice
                onDismissed: root.notice = ""
            }

            JobStrip {
                id: strip

                anchors.bottom: parent.bottom
                width: parent.width
                height: implicitHeight
            }
        }
    ]

    Item {
        StoreView {
            id: discoverView

            anchors.fill: parent
            anchors.bottomMargin: root.bottomInset
            onReturned: {
                if (listIndex === 1)
                    categoryGrid.forceActiveFocus(Qt.OtherFocusReason);
                else
                    discoverPage.forceActiveFocus(Qt.OtherFocusReason);
            }

            DiscoverPage {
                id: discoverPage

                onCategoryOpened: (id, name) => {
                    root.categoryName = name;
                    Store.showCategory(id);
                    categoryGrid.currentIndex = 0;
                    categoryGrid.positionViewAtBeginning();
                    discoverView.listIndex = 1;
                    categoryGrid.forceActiveFocus(Qt.OtherFocusReason);
                }
                onApplicationOpened: key => discoverView.openApplication(key)
            }

            ApplicationGrid {
                id: categoryGrid

                objectName: "categoryGrid"
                title: root.categoryName
                subtitle: count.toLocaleString(Qt.locale(), "f", 0)
                showBack: true
                applications: Store.categoryResults
                onBack: discoverView.goBack()
                onOpened: key => discoverView.openApplication(key)
            }

            ApplicationPage {
                openKey: discoverView.openKey
                onBack: discoverView.goBack()
            }
        }
    }

    Item {
        StoreView {
            id: searchView

            anchors.fill: parent
            anchors.bottomMargin: root.bottomInset
            onReturned: searchPage.focusResults()

            SearchPage {
                id: searchPage

                onOpened: key => searchView.openApplication(key)
            }

            ApplicationPage {
                openKey: searchView.openKey
                onBack: searchView.goBack()
            }
        }
    }

    Item {
        StoreView {
            id: installedView

            anchors.fill: parent
            anchors.bottomMargin: root.bottomInset
            onReturned: installedPage.focusResults()

            InstalledPage {
                id: installedPage

                onOpened: key => installedView.openApplication(key)
            }

            ApplicationPage {
                openKey: installedView.openKey
                onBack: installedView.goBack()
            }
        }
    }

    Item {
        SourcesPage {
            anchors.fill: parent
            anchors.bottomMargin: root.bottomInset
        }
    }
}
