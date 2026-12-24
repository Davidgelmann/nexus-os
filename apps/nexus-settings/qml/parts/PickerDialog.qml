pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI

// Choice from a long list with a search field. `options` is a list of
// { value, label, detail, icon } objects, where detail and icon are optional.
NexusDialog {
    id: root

    property var options: []
    property var currentValue
    property string placeholder: qsTr("Search")
    // Shown while the list is still being read.
    property bool loading: false

    readonly property string filter: search.text.trim().toLowerCase()
    readonly property var matches: filter.length === 0 ? options : options.filter(option => (option.label + " " + (option.detail ?? "") + " " + option.value).toLowerCase().includes(filter))

    signal picked(var value)

    function ask(): void {
        search.clear();
        show();
        selectCurrent();
    }

    function selectCurrent(): void {
        list.currentIndex = Math.max(0, matches.findIndex(option => option.value === currentValue));
        list.positionViewAtIndex(list.currentIndex, ListView.Center);
    }

    preferredWidth: 480
    confirmText: qsTr("Choose")
    confirmEnabled: list.currentIndex >= 0 && list.currentIndex < matches.length
    onAccepted: picked(matches[list.currentIndex].value)
    onOptionsChanged: {
        if (open)
            selectCurrent();
    }

    NexusTextField {
        id: search

        objectName: "pickerSearch"
        Layout.fillWidth: true
        symbol: "edit-find-symbolic"
        placeholderText: root.placeholder
        onTextEdited: list.currentIndex = 0
        onAccepted: root.accept()

        Keys.onDownPressed: list.incrementCurrentIndex()
        Keys.onUpPressed: list.decrementCurrentIndex()
        Keys.onPressed: event => {
            const page = event.key === Qt.Key_PageDown ? 6 : event.key === Qt.Key_PageUp ? -6 : 0;
            if (page !== 0) {
                list.currentIndex = Math.max(0, Math.min(list.count - 1, list.currentIndex + page));
                event.accepted = true;
            }
        }
    }

    ListView {
        id: list

        objectName: "pickerList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredHeight: 320
        Layout.minimumHeight: 96
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: Theme.durationFast
        model: root.matches
        T.ScrollBar.vertical: NexusScrollBar {}

        Accessible.role: Accessible.List
        Accessible.name: root.title

        delegate: NexusListItem {
            required property var modelData
            required property int index

            width: ListView.view.width - 12
            // The arrow keys of the search field move through the list.
            focusPolicy: Qt.NoFocus
            text: modelData.label
            subtitle: modelData.detail ?? ""
            picture: modelData.icon ? "image://icon/" + encodeURIComponent(modelData.icon) : ""
            current: ListView.isCurrentItem
            onClicked: list.currentIndex = index
            onDoubleClicked: root.accept()
        }

        NexusLabel {
            anchors.centerIn: parent
            width: parent.width
            visible: list.count === 0
            horizontalAlignment: Text.AlignHCenter
            role: NexusLabel.Role.Secondary
            text: root.loading ? qsTr("Reading the list…") : qsTr("Nothing found")
        }
    }
}
