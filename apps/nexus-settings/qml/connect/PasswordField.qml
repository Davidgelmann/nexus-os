import QtQuick
import Nexus.UI

// Text field for a password with a button that shows it.
NexusTextField {
    id: root

    property bool revealed: false

    echoMode: revealed ? TextInput.Normal : TextInput.Password
    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
    rightPadding: reveal.width + Theme.spaceXs
    Accessible.passwordEdit: !revealed

    NexusIconButton {
        id: reveal

        objectName: "revealPassword"
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        symbol: root.revealed ? "view-visible-off-symbolic" : "view-visible-symbolic"
        text: root.revealed ? qsTr("Hide password") : qsTr("Show password")
        onClicked: root.revealed = !root.revealed
    }
}
