import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

FocusScope {
    id: root

    readonly property int margin: width < 500 ? Theme.spaceMd : Theme.spaceXl
    readonly property bool hasText: Store.searchText.length > 0

    signal opened(string key)

    function focusField(): void {
        field.forceActiveFocus(Qt.ShortcutFocusReason);
        field.selectAll();
    }

    function focusResults(): void {
        grid.forceActiveFocus(Qt.OtherFocusReason);
    }

    ColumnLayout {
        id: top

        x: Math.round((root.width - width) / 2)
        y: root.margin
        width: Math.min(root.width - 2 * root.margin, 760)
        spacing: Theme.spaceLg

        NexusLabel {
            Layout.fillWidth: true
            role: NexusLabel.Role.Title
            text: qsTr("Search")
        }

        NexusTextField {
            id: field

            objectName: "searchField"
            Layout.fillWidth: true
            focus: true
            symbol: "search-symbolic"
            placeholderText: qsTr("Name or what it should do")
            maximumLength: 200
            enabled: Store.catalogueCount > 0 || Store.flatpakReady
            onTextEdited: Store.searchText = text

            Keys.onDownPressed: {
                if (grid.count > 0)
                    grid.forceActiveFocus(Qt.TabFocusReason);
            }
            Keys.onReturnPressed: {
                if (grid.count > 0)
                    root.opened(Store.searchResults.keyAt(0));
            }
        }
    }

    ApplicationGrid {
        id: grid

        objectName: "searchGrid"
        anchors.fill: parent
        anchors.topMargin: top.y + top.height + Theme.spaceMd
        applications: Store.searchResults
        visible: count > 0
        onOpened: key => root.opened(key)
    }

    CatalogueNotice {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * root.margin, 480)
        visible: Store.catalogueCount === 0 && grid.count === 0 && !(root.hasText && Store.flatpakReady)
    }

    EmptyState {
        objectName: "searchState"
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * root.margin, 480)
        visible: grid.count === 0 && (Store.catalogueCount > 0 || (root.hasText && Store.flatpakReady)) && !Store.searching
        symbol: "search-symbolic"
        title: root.hasText ? qsTr("Nothing found") : qsTr("What are you looking for?")
        text: root.hasText ? qsTr("No application matches \"%1\". Check the spelling or try a more general word.").arg(Store.searchText) : qsTr("Type a name, or a word such as \"photo\" or \"chess\".")
    }
}
