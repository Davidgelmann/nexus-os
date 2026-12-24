import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit

Item {
    id: root

    readonly property bool anyReady: Store.flatpakReady || Store.ubuntuReady
    // Only once a source has answered, so nothing flashes at the start.
    readonly property string gap: Store.checkingSources ? "" : !Store.flatpakReady && !Store.ubuntuReady ? "" : !Store.flatpakReady ? qsTr("The Flatpak service is not available, so Flatpak applications are not listed.") : !Store.ubuntuReady ? qsTr("Ubuntu's package service is not available, so Ubuntu packages are not listed.") : ""

    signal opened(string key)

    function focusResults(): void {
        grid.forceActiveFocus(Qt.OtherFocusReason);
    }

    MessageBanner {
        id: banner

        objectName: "installedGap"
        x: grid.leftMargin
        y: grid.margin
        width: grid.usableWidth
        dismissible: false
        text: root.gap
    }

    ApplicationGrid {
        id: grid

        objectName: "installedGrid"
        anchors.fill: parent
        anchors.topMargin: banner.visible ? banner.y + banner.height : 0
        title: qsTr("Installed")
        subtitle: count > 0 ? count.toLocaleString(Qt.locale(), "f", 0) : ""
        applications: Store.installed
        onOpened: key => root.opened(key)
    }

    EmptyState {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * grid.margin, 480)
        visible: grid.count === 0 && !Store.checkingSources && !Store.loading
        symbol: root.anyReady ? "package-symbolic" : "dialog-warning-symbolic"
        title: root.anyReady ? qsTr("No applications to show") : qsTr("The software services are not available")
        text: root.anyReady ? qsTr("Applications that you install appear here. Ubuntu packages are listed once the catalogue is there.") : qsTr("Neither Flatpak nor Ubuntu's package service answers, so the installed applications are not known.")
    }
}
