import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Asks for the name of a new folder or a new name for a file, and says what is
// wrong with it while the user types.
NexusDialog {
    id: root

    required property FileOperations operations
    property url folder
    // Name before renaming, or empty for a new folder.
    property string currentName

    readonly property string problem: field.text === shownName ? "" : operations.problemWithName(folder, field.text, currentName)
    property string shownName

    signal named(string name)

    function askNewFolder(parent: url): void {
        folder = parent;
        currentName = "";
        title = qsTr("New folder");
        confirmText = qsTr("Create");
        shownName = "";
        field.text = "";
        show();
    }

    function askNewName(parent: url, name: string, isFolder: bool): void {
        folder = parent;
        currentName = name;
        title = isFolder ? qsTr("Rename folder") : qsTr("Rename file");
        confirmText = qsTr("Rename");
        field.text = name;
        // The field cannot hold every character that a name can, for example a
        // line break. What it shows is not a new name until the user edits it.
        shownName = field.text;
        show();
        // The ending usually stays.
        const ending = isFolder ? null : name.match(/(\.tar)?\.[^.]+$/);
        field.select(0, ending && ending.index > 0 ? ending.index : field.length);
    }

    preferredWidth: 420
    confirmEnabled: field.text.length > 0 && problem.length === 0
    onAccepted: {
        if (field.text !== shownName)
            named(field.text);
    }

    NexusTextField {
        id: field

        objectName: "nameField"
        Layout.fillWidth: true
        placeholderText: qsTr("Name")
        invalid: text.length > 0 && root.problem.length > 0
        onAccepted: root.accept()
    }

    NexusLabel {
        objectName: "nameProblem"
        Layout.fillWidth: true
        visible: field.invalid
        color: Theme.colors.danger
        text: root.problem
    }
}
