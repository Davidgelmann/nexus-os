pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI
import Nexus.ShellKit

// The content of one notification, job or group heading. Toast and
// HistoryEntry add the surface and the behaviour around it. The required
// properties are the roles of NotificationList.
Item {
    id: root

    required property int index
    required property bool group
    required property bool grouped
    required property int groupCount
    required property int groupHidden
    required property bool groupExpanded
    required property bool job
    required property string summary
    required property string body
    required property string spoken
    required property string appName
    required property string appIcon
    required property string origin
    required property string icon
    required property var image
    required property date time
    required property bool critical
    required property int timeout
    required property bool defaultAction
    required property list<string> actionNames
    required property list<string> actionLabels
    required property bool canReply
    required property string replyLabel
    required property string replyHint
    required property string replySend
    required property bool running
    required property bool paused
    required property bool failed
    required property int percent
    required property bool canPause
    required property bool canCancel
    required property url result

    // The list that this row is from.
    required property NotificationList entries
    // The current time, for the age.
    property date now: new Date()
    property int bodyLines: 4
    property int padding: Theme.spaceMd - 2
    // Only the current row of the history takes part in the Tab order.
    property bool buttonsInTabOrder: true
    // The user writes a reply now.
    property bool replying: false

    readonly property int buttonFocus: buttonsInTabOrder ? Qt.TabFocus : Qt.NoFocus
    readonly property string application: origin === "" ? appName : appName + " · " + origin
    readonly property string timeLabel: NotificationCenter.timeText(time, now)
    readonly property bool hasActions: canReply || actionNames.length > 0 || result.toString() !== "" || (running && canCancel)
    readonly property string jobState: failed ? qsTr("Failed") : paused ? qsTr("Paused") : ""

    // The application's own icon or picture was used, so the toast is done.
    signal used

    function activate(): void {
        if (defaultAction) {
            entries.invokeDefault(index);
            used();
        } else if (result.toString() !== "") {
            openResult();
        }
    }

    function openResult(): void {
        AppLauncher.openUrl(result);
        entries.close(index);
        used();
    }

    function openLink(link: string): void {
        const url = NotificationCenter.safeLink(link, job);
        if (url.toString() !== "") {
            AppLauncher.openUrl(url);
            used();
        }
    }

    function sendReply(): void {
        if (replyField.text.trim() === "")
            return;
        entries.reply(index, replyField.text);
        replying = false;
        used();
    }

    implicitHeight: column.implicitHeight + 2 * padding

    Accessible.role: Accessible.Notification
    Accessible.name: group ? qsTr("%1, %n notification(s)", "", groupCount).arg(appName) : summary
    Accessible.description: group ? "" : [appName, jobState, spoken, timeLabel].filter(part => part !== "").join(", ")

    ColumnLayout {
        id: column

        x: root.padding
        y: root.padding
        width: root.width - 2 * root.padding
        spacing: Theme.spaceSm

        // Who sent it, and when.
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: -Theme.spaceXs
            Layout.rightMargin: -Theme.spaceXs - 2
            Layout.preferredHeight: 28
            spacing: Theme.spaceSm
            visible: !root.grouped

            NexusIcon {
                visible: name !== ""
                name: root.appIcon !== "" ? root.appIcon : root.icon
                size: 18
            }

            Glyph {
                visible: root.appIcon === "" && root.icon === ""
                name: "bell"
                size: 18
                color: Theme.colors.textSecondary
            }

            Text {
                Layout.fillWidth: true
                text: root.application
                color: root.group ? Theme.colors.textPrimary : Theme.colors.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: root.group ? Theme.fontBody : Theme.fontCaption
                font.weight: root.group ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
                textFormat: Text.PlainText
                Accessible.ignored: true
            }

            ImportantMark {
                visible: root.critical && !root.group
            }

            TimeLabel {
                visible: !root.group
            }

            ActionButton {
                visible: root.group && (root.groupHidden > 0 || root.groupExpanded)
                implicitHeight: 28
                focusPolicy: root.buttonFocus
                text: root.groupExpanded ? qsTr("Show less") : qsTr("%n more", "", root.groupHidden)
                onClicked: root.entries.setGroupExpanded(root.index, !root.groupExpanded)
            }

            CloseButton {}
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceMd
            visible: !root.group

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    Layout.rightMargin: root.grouped && picture.visible ? 0 : -Theme.spaceXs - 2
                    spacing: Theme.spaceSm

                    Text {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        Layout.topMargin: root.grouped ? 5 : 0
                        visible: text !== ""
                        text: root.summary
                        color: Theme.colors.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        Accessible.ignored: true
                    }

                    ImportantMark {
                        visible: root.critical && root.grouped
                    }

                    TimeLabel {
                        visible: root.grouped
                    }

                    CloseButton {
                        visible: root.grouped && !picture.visible
                    }
                }

                Text {
                    id: bodyText

                    Layout.fillWidth: true
                    visible: text !== ""
                    text: root.body
                    color: Theme.colors.textSecondary
                    linkColor: Theme.colors.accent
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    lineHeight: 1.15
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    maximumLineCount: root.bodyLines
                    elide: Text.ElideRight
                    // NotificationList made this markup safe.
                    textFormat: Text.StyledText
                    onLinkActivated: link => root.openLink(link)
                    Accessible.ignored: true

                    HoverHandler {
                        enabled: bodyText.hoveredLink !== ""
                        cursorShape: Qt.PointingHandCursor
                    }
                }
            }

            NotificationImage {
                id: picture

                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 56
                Layout.preferredHeight: 56
                visible: hasImage
                image: root.image
                radius: Theme.radiusMd
            }

            NexusIcon {
                Layout.alignment: Qt.AlignTop
                visible: !picture.visible && root.appIcon !== "" && root.icon !== "" && root.icon !== root.appIcon
                name: root.icon
                size: 40
            }
        }

        // Progress of a job.
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm
            visible: root.running && !root.group

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 6
                radius: 3
                color: Theme.colors.surfaceHover
                Accessible.role: Accessible.ProgressBar
                Accessible.name: qsTr("%1 percent").arg(root.percent)

                Rectangle {
                    width: Math.max(parent.height, parent.width * root.percent / 100)
                    height: parent.height
                    radius: parent.radius
                    color: root.paused ? Theme.colors.controlBorder : Theme.colors.accent

                    Behavior on width {
                        NumberAnimation {
                            duration: Theme.durationNormal
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            }

            Text {
                text: root.paused ? root.jobState : qsTr("%1%").arg(root.percent)
                color: Theme.colors.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.features: ({
                        "tnum": 1
                    })
                textFormat: Text.PlainText
                Accessible.ignored: true
            }

            IconButton {
                visible: root.canPause
                focusPolicy: root.buttonFocus
                glyph: root.paused ? "play" : "pause"
                text: root.paused ? qsTr("Continue") : qsTr("Pause")
                onClicked: root.paused ? root.entries.resumeJob(root.index) : root.entries.pauseJob(root.index)
            }
        }

        Flow {
            id: actions

            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceXs
            spacing: Theme.spaceSm
            visible: !root.group && !root.replying && root.hasActions

            ActionButton {
                visible: root.canReply
                focusPolicy: root.buttonFocus
                text: root.replyLabel !== "" ? root.replyLabel : qsTr("Reply")
                onClicked: root.replying = true
            }

            Repeater {
                model: root.actionNames.length

                ActionButton {
                    required property int modelData

                    width: Math.min(implicitWidth, actions.width)
                    focusPolicy: root.buttonFocus
                    text: root.actionLabels[modelData] ?? root.actionNames[modelData] ?? ""
                    onClicked: {
                        root.entries.invoke(root.index, root.actionNames[modelData]);
                        root.used();
                    }
                }
            }

            ActionButton {
                visible: root.result.toString() !== ""
                focusPolicy: root.buttonFocus
                text: qsTr("Open")
                onClicked: root.openResult()
            }

            ActionButton {
                visible: root.running && root.canCancel
                focusPolicy: root.buttonFocus
                text: qsTr("Cancel")
                onClicked: root.entries.cancelJob(root.index)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceXs
            spacing: Theme.spaceSm
            visible: root.replying

            onVisibleChanged: {
                if (visible)
                    replyField.forceActiveFocus(Qt.OtherFocusReason);
            }

            T.TextField {
                id: replyField

                Layout.fillWidth: true
                implicitHeight: 36
                leftPadding: Theme.spaceSm + 2
                rightPadding: Theme.spaceSm + 2
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.colors.textPrimary
                placeholderText: root.replyHint !== "" ? root.replyHint : qsTr("Write a reply")
                placeholderTextColor: Theme.colors.textSecondary
                selectionColor: Theme.colors.accent
                selectedTextColor: Theme.colors.onAccent
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                maximumLength: 4000
                selectByMouse: true
                Accessible.name: placeholderText

                onAccepted: root.sendReply()
                Keys.onEscapePressed: {
                    root.replying = false;
                }

                background: Rectangle {
                    radius: Theme.radiusMd
                    color: Theme.colors.background
                    border.width: replyField.activeFocus ? 2 : 1
                    border.color: replyField.activeFocus ? Theme.colors.focus : Theme.colors.controlBorder
                }

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: replyField.leftPadding
                    anchors.rightMargin: replyField.rightPadding
                    visible: replyField.text === "" && replyField.preeditText === ""
                    text: replyField.placeholderText
                    font: replyField.font
                    color: replyField.placeholderTextColor
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    Accessible.ignored: true
                }
            }

            ActionButton {
                implicitHeight: 36
                primary: true
                enabled: replyField.text.trim() !== ""
                text: root.replySend !== "" ? root.replySend : qsTr("Send")
                onClicked: root.sendReply()
            }
        }
    }

    component TimeLabel: Text {
        text: root.failed ? root.jobState : root.timeLabel
        color: Theme.colors.textSecondary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontCaption
        textFormat: Text.PlainText
        Accessible.ignored: true
    }

    component ImportantMark: Row {
        spacing: Theme.spaceXs

        Glyph {
            anchors.verticalCenter: parent.verticalCenter
            name: "warning"
            size: 16
            color: Theme.colors.accent
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Important")
            color: Theme.colors.accent
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }
    }

    component CloseButton: IconButton {
        glyph: "close"
        focusPolicy: root.buttonFocus
        text: root.group ? qsTr("Clear all from %1").arg(root.appName) : root.running ? qsTr("Hide") : qsTr("Clear")
        onClicked: root.entries.close(root.index)
    }
}
