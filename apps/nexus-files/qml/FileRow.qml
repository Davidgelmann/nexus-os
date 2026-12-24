import QtQuick
import QtQuick.Layouts
import Nexus.UI

// A file in the list, with the columns of ListHeader.
FileItem {
    id: root

    property ListColumns columns

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 12

        FileIcon {
            Layout.preferredWidth: 32
            Layout.preferredHeight: 32
            iconName: root.iconName
            iconSize: 32
            link: root.link
            picture: root.picture
            source: root.url
            version: root.version
        }

        Text {
            Layout.fillWidth: true
            text: root.name
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.colors.textPrimary
            elide: Text.ElideMiddle
            textFormat: Text.PlainText
            Accessible.ignored: true
        }

        Repeater {
            model: [
                {
                    width: root.columns.modified,
                    text: root.modifiedText,
                    right: false
                },
                {
                    width: root.columns.type,
                    text: root.typeText,
                    right: false
                },
                {
                    width: root.columns.size,
                    text: root.sizeText,
                    right: true
                }
            ]

            Text {
                required property var modelData

                Layout.preferredWidth: modelData.width
                visible: modelData.width > 0
                text: modelData.text
                font.family: Theme.fontFamily
                font.pixelSize: 13
                color: Theme.colors.textSecondary
                horizontalAlignment: modelData.right ? Text.AlignRight : Text.AlignLeft
                elide: Text.ElideRight
                textFormat: Text.PlainText
                Accessible.ignored: true
            }
        }
    }
}
