pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

// What the catalogue has: its categories and its newest releases.
NexusPage {
    id: root

    property bool flathubHintHidden: false

    readonly property bool hasCatalogue: Store.catalogueCount > 0
    readonly property int columns: Math.max(1, Math.floor((Math.min(width - 2 * contentMargin, maximumContentWidth) + 12) / 220))
    readonly property int wideColumns: Math.max(1, Math.floor((Math.min(width - 2 * contentMargin, maximumContentWidth) + 12) / 300))

    signal categoryOpened(string id, string name)
    signal applicationOpened(string key)

    title: qsTr("Discover")

    CatalogueNotice {
        Layout.fillWidth: true
        Layout.topMargin: Theme.spaceXl
        visible: !root.hasCatalogue
    }

    MessageBanner {
        objectName: "flathubHint"
        Layout.fillWidth: true
        text: root.hasCatalogue && Store.flatpakReady && Store.flatpak?.flathub === "missing" && !Store.refreshing && !root.flathubHintHidden ? qsTr("Flathub is not set up. It offers applications from their own developers.") : ""
        onDismissed: root.flathubHintHidden = true

        NexusButton {
            text: qsTr("Add Flathub")
            onClicked: Store.enableFlathub()
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.hasCatalogue
        spacing: 12

        NexusLabel {
            role: NexusLabel.Role.Heading
            text: qsTr("Categories")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.columns
            columnSpacing: 12
            rowSpacing: 12
            uniformCellWidths: true

            Repeater {
                model: Store.categories

                CategoryTile {
                    Layout.fillWidth: true
                    onClicked: root.categoryOpened(modelData.id, modelData.name)
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.hasCatalogue && Store.recent.count > 0
        spacing: 12

        NexusLabel {
            role: NexusLabel.Role.Heading
            text: qsTr("Newest releases")
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.wideColumns
            columnSpacing: 12
            rowSpacing: 12
            uniformCellWidths: true

            Repeater {
                model: Store.recent

                ApplicationTile {
                    Layout.fillWidth: true
                    showReleased: true
                    onOpened: key => root.applicationOpened(key)
                }
            }
        }
    }
}
