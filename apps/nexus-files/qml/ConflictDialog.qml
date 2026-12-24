import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Question of a running operation: what to do with a file that already exists,
// or with one that could not be copied. Starts on the answer that loses
// nothing.
NexusDialog {
    id: root

    required property FileOperations operations
    readonly property var question: operations.question
    // Kept while the dialog fades out and the question is gone already.
    property var shown: ({})

    property int choice: FileTask.Answer.KeepBoth

    readonly property var options: {
        const list = [];
        if (shown.canKeepBoth)
            list.push({
                value: FileTask.Answer.KeepBoth,
                label: qsTr("Keep both")
            });
        if (shown.canRetry)
            list.push({
                value: FileTask.Answer.Retry,
                label: qsTr("Try again")
            });
        if (shown.canSkip)
            list.push({
                value: FileTask.Answer.Skip,
                label: qsTr("Skip")
            });
        if (shown.canReplace)
            list.push({
                value: FileTask.Answer.Replace,
                label: shown.folder ? qsTr("Merge") : qsTr("Replace")
            });
        return list;
    }

    readonly property string explanation: {
        switch (choice) {
        case FileTask.Answer.KeepBoth:
            return qsTr("The new one gets a number in its name.");
        case FileTask.Answer.Skip:
            return qsTr("It stays where it is. The rest goes on.");
        case FileTask.Answer.Retry:
            return qsTr("Tries the same file once more.");
        default:
            return shown.folder ? qsTr("Puts the content into the folder that is there. Asks again about files that exist in both.") : qsTr("The file that is there is lost.");
        }
    }

    function update(): void {
        if (question.text === undefined) {
            close();
            return;
        }
        shown = question;
        choice = options.length > 0 ? options[0].value : FileTask.Answer.Cancel;
        forAll.checked = false;
        show();
    }

    onQuestionChanged: update()

    title: shown.conflict ? shown.folder ? qsTr("Folder already exists") : qsTr("File already exists") : qsTr("Something went wrong")
    text: shown.text ?? ""
    cancelText: qsTr("Stop")
    confirmText: qsTr("Continue")
    confirmEnabled: options.length > 0
    destructive: choice === FileTask.Answer.Replace && !shown.folder
    preferredWidth: 480
    // The next question may be there at once.
    closeOnAccept: false
    onAccepted: operations.answer(choice, forAll.checked)
    onRejected: operations.answer(FileTask.Answer.Cancel, false)

    SegmentedControl {
        objectName: "conflictChoice"
        Layout.fillWidth: true
        accessibleName: qsTr("What to do")
        options: root.options
        currentValue: root.choice
        onSelected: value => root.choice = value
    }

    NexusLabel {
        Layout.fillWidth: true
        role: NexusLabel.Role.Secondary
        text: root.explanation
    }

    GridLayout {
        Layout.fillWidth: true
        visible: root.shown.conflict === true && (root.shown.sourceDetails.length > 0 || root.shown.targetDetails.length > 0)
        columns: 2
        columnSpacing: Theme.spaceMd
        rowSpacing: Theme.spaceXs

        NexusLabel {
            role: NexusLabel.Role.Secondary
            text: qsTr("New")
        }

        NexusLabel {
            Layout.fillWidth: true
            text: root.shown.sourceDetails ?? ""
        }

        NexusLabel {
            role: NexusLabel.Role.Secondary
            text: qsTr("Already there")
        }

        NexusLabel {
            Layout.fillWidth: true
            text: root.shown.targetDetails ?? ""
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.shown.canApplyToAll === true && root.choice !== FileTask.Answer.Retry
        spacing: Theme.spaceMd

        NexusLabel {
            Layout.fillWidth: true
            text: !root.shown.conflict ? qsTr("Do this for all errors") : root.shown.folder ? qsTr("Do this for all folders") : qsTr("Do this for all files")
        }

        NexusSwitch {
            id: forAll

            objectName: "conflictForAll"
            Accessible.name: qsTr("Apply to all")
        }
    }
}
