import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Nexus.UI
import Nexus.AppKit

// Content of one tab: the terminal, its scroll bar, the search and the message
// about a program that failed.
FocusScope {
    id: root

    property alias command: session.command
    property alias directory: session.directory
    property alias view: view
    property alias session: session
    property int fontSize: TerminalSettings.fontSize
    property bool current: false
    // Off while a dialog has the focus.
    property bool takesFocus: true
    property bool started: false
    // Rang while another tab was shown.
    property bool attention: false

    readonly property string title: session.title
    readonly property bool failed: session.failure.length > 0

    signal completed
    signal closeRequested
    signal pasteNeedsConfirmation(string text)
    signal contextMenuRequested(real x, real y)
    signal linkActivated(url link)

    function find(): void {
        findBar.show();
    }

    function start(): void {
        session.start();
        view.forceActiveFocus(Qt.OtherFocusReason);
    }

    onCurrentChanged: {
        if (current) {
            attention = false;
            entrance.restart();
            if (takesFocus)
                view.forceActiveFocus(Qt.OtherFocusReason);
        }
    }

    // The old page goes at once, so two texts never overlap.
    visible: current
    transform: Translate {
        id: offset
    }

    ParallelAnimation {
        id: entrance

        NumberAnimation {
            target: root
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.durationNormal
        }

        NumberAnimation {
            target: offset
            property: "x"
            from: Theme.spaceLg
            to: 0
            duration: Theme.durationSlow
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Theme.easeGlide
        }
    }

    TerminalSession {
        id: session

        scrollbackLines: TerminalSettings.scrollbackLines
        onCompleted: root.completed()
        onBell: {
            if (root.current)
                flash.restart();
            else
                root.attention = true;
        }
    }

    TerminalView {
        id: view

        objectName: "view"
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.topMargin: 12
        anchors.rightMargin: 14
        anchors.bottomMargin: message.visible ? message.height + 2 * Theme.spaceSm : 10
        focus: true
        session: session
        fontFamily: TerminalSettings.fontFamily
        fontSize: root.fontSize
        cursorShape: TerminalSettings.cursorShape
        reducedMotion: Theme.reducedMotion
        dark: Theme.dark
        textColor: Theme.colors.textPrimary
        fillColorBehind: Theme.dark ? Theme.colors.background : Theme.colors.surface
        accentColor: Theme.colors.accent
        accentTextColor: Theme.colors.onAccent
        matchColor: Theme.colors.accentSubtle

        Accessible.role: Accessible.Terminal
        Accessible.name: qsTr("Terminal, %1").arg(session.title)
        Accessible.focusable: true

        // Not earlier, so the program knows the right size from the beginning.
        onGridChanged: {
            if (root.started)
                return;
            root.started = true;
            session.start();
        }
        onPasteNeedsConfirmation: text => root.pasteNeedsConfirmation(text)
        onContextMenuRequested: (x, y) => root.contextMenuRequested(x + view.x, y + view.y)
        onLinkActivated: link => root.linkActivated(link)

        Keys.onReturnPressed: event => {
            if (root.failed)
                root.closeRequested();
            else
                event.accepted = false;
        }
        // The view takes every key while its program runs.
        Keys.priority: Keys.AfterItem
    }

    T.ScrollBar {
        id: scrollBar

        objectName: "scrollBar"
        anchors.right: parent.right
        anchors.rightMargin: 2
        anchors.top: parent.top
        anchors.topMargin: Theme.spaceMd
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.spaceMd
        width: 10
        padding: 2
        orientation: Qt.Vertical
        minimumSize: 0.08
        visible: view.scrollSize < 1
        size: view.scrollSize
        onPositionChanged: {
            if (pressed)
                view.scrollTo(position);
        }

        Binding on position {
            when: !scrollBar.pressed
            value: view.scrollPosition
        }

        contentItem: Rectangle {
            radius: 3
            color: Theme.colors.controlBorder
            opacity: scrollBar.pressed ? 1 : scrollBar.hovered || !view.atEnd ? 0.8 : 0.35

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.durationNormal
                }
            }
        }
    }

    // Bell: the edge of the pane lights up for a moment.
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusLg
        color: "transparent"
        border.width: 2
        border.color: Theme.colors.accent
        opacity: 0

        NumberAnimation on opacity {
            id: flash

            running: false
            from: 0.8
            to: 0
            // Shown in one step with Reduce motion.
            duration: Theme.reducedMotion ? 0 : 500
        }
    }

    NexusButton {
        objectName: "scrollToEnd"
        anchors.right: parent.right
        anchors.rightMargin: Theme.spaceLg
        anchors.bottom: message.visible ? message.top : parent.bottom
        anchors.bottomMargin: 12
        visible: opacity > 0
        opacity: view.atEnd ? 0 : 1
        focusPolicy: Qt.NoFocus
        symbol: "go-bottom-symbolic"
        text: qsTr("Newest output")
        onClicked: view.scrollToEnd()

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.durationNormal
            }
        }
    }

    FindBar {
        id: findBar

        objectName: "findBar"
        anchors.right: parent.right
        anchors.rightMargin: Theme.spaceMd
        anchors.top: parent.top
        anchors.topMargin: Theme.spaceSm
        width: Math.min(implicitWidth, root.width - 2 * Theme.spaceMd)
        view: view
        onClosed: view.forceActiveFocus(Qt.OtherFocusReason)
    }

    MessageBanner {
        id: message

        objectName: "failure"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Theme.spaceSm
        height: implicitHeight
        error: true
        dismissible: false
        text: session.failure

        NexusButton {
            objectName: "startAgain"
            text: qsTr("Start again")
            onClicked: root.start()
        }

        NexusButton {
            text: qsTr("Close tab")
            onClicked: root.closeRequested()
        }
    }
}
