import QtQuick
import Nexus.UI

// Picture and name of the person who is logged in.
Item {
    id: root

    implicitWidth: label.x + label.implicitWidth
    implicitHeight: 36

    Accessible.role: Accessible.StaticText
    Accessible.name: qsTr("Signed in as %1").arg(UserInfo.name)

    Rectangle {
        id: circle

        width: root.height
        height: root.height
        radius: height / 2
        visible: !picture.available
        color: Theme.colors.accentSubtle

        NexusLabel {
            anchors.centerIn: parent
            color: Theme.colors.accent
            font.weight: Font.DemiBold
            // The first character can be longer than one unit of UTF-16.
            text: Array.from(UserInfo.name)[0]?.toLocaleUpperCase() ?? ""
            Accessible.ignored: true
        }
    }

    RoundPicture {
        id: picture

        width: root.height
        height: root.height
        path: UserInfo.picture
        Accessible.ignored: true
    }

    NexusLabel {
        id: label

        x: circle.width + 12
        width: root.width - x
        anchors.verticalCenter: parent.verticalCenter
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
        font.weight: Font.Medium
        text: UserInfo.name
        Accessible.ignored: true
    }
}
