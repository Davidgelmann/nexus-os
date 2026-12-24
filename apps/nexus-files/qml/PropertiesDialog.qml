pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Facts about the selected files.
NexusDialog {
    id: root

    function showFor(urls: list<url>): void {
        properties.urls = urls;
        show();
    }

    // Stops counting the content of a large folder.
    onClosed: properties.urls = []
    cancelText: ""
    confirmText: qsTr("Close")
    preferredWidth: 460

    FileProperties {
        id: properties

        // The dialog still shows the last values while it fades out.
        onChanged: {
            if (urls.length > 0) {
                nameLabel.text = name;
                icon.name = iconName;
                rows.model = properties.rows;
            }
        }
        onSizeChanged: {
            if (urls.length > 0)
                sizeLabel.text = sizeText;
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceMd

        ThemeIcon {
            id: icon

            Layout.preferredWidth: size
            Layout.preferredHeight: size
            size: 64
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            NexusLabel {
                id: nameLabel

                objectName: "propertiesName"
                Layout.fillWidth: true
                role: NexusLabel.Role.Heading
                maximumLineCount: 3
                elide: Text.ElideRight
            }

            NexusLabel {
                id: sizeLabel

                objectName: "propertiesSize"
                Layout.fillWidth: true
                visible: text.length > 0
                role: NexusLabel.Role.Secondary
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.colors.border
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        Repeater {
            id: rows

            RowLayout {
                id: row

                required property var modelData

                Layout.fillWidth: true
                spacing: Theme.spaceMd

                NexusLabel {
                    Layout.preferredWidth: 124
                    Layout.alignment: Qt.AlignTop
                    role: NexusLabel.Role.Secondary
                    text: row.modelData.label
                }

                NexusLabel {
                    Layout.fillWidth: true
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    text: row.modelData.value
                }
            }
        }
    }
}
