pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.AppKit
import Nexus.ShellKit
import Nexus.UI

AppWindow {
    id: root

    // Tests set these to see the first step as it is on a live medium.
    property bool live: Setup.liveSession
    property string installer: "nexus-installer"

    readonly property list<string> stepIds: ["greeting", "look", "connect", "applications", "tips", "done"]
    readonly property list<string> stepNames: [qsTr("Greeting"), qsTr("Look"), qsTr("Connect"), qsTr("Applications"), qsTr("Tips"), qsTr("Done")]
    property int step: 0
    readonly property bool first: step === 0
    readonly property bool last: step === stepIds.length - 1

    readonly property string store: "io.github.davidgelmann.NexusStore"

    function installed(places: var): var {
        return places.filter(place => Setup.installed(place.id));
    }

    function goTo(index: int): void {
        step = Math.max(0, Math.min(stepIds.length - 1, index));
    }

    function forward(): void {
        if (!last)
            goTo(step + 1);
        else if (stack.settled) // A held key must not walk through and close.
            close();
    }

    function openRequestedStep(): void {
        const index = stepIds.indexOf(LaunchRequest.page);
        if (index >= 0)
            goTo(index);
        else if (LaunchRequest.page.length > 0)
            console.warn("Unknown page:", LaunchRequest.page);
    }

    function open(desktopId: string): void {
        problem.text = "";
        AppLauncher.launch(desktopId);
    }

    title: qsTr("Welcome")
    width: 960
    height: 720

    onStepChanged: {
        problem.text = "";
        // `first` and `last` may not be up to date yet.
        // Skipping is an answer too: Welcome does not come back by itself.
        if (step === stepIds.length - 1)
            donePage.saveFailed = !Setup.setFinished();
        // The control that had focus may be on the page that just left.
        if (!nextButton.activeFocus && !(backButton.activeFocus && step > 0))
            nextButton.forceActiveFocus(Qt.OtherFocusReason);
    }

    // Closing early is an answer too, or it would open at every login. A choice
    // on the last step is kept.
    onClosing: Setup.setFinished()

    Component.onCompleted: {
        openRequestedStep();
        nextButton.forceActiveFocus(Qt.OtherFocusReason);
        if (first)
            greetingPage.play();
    }

    Connections {
        target: LaunchRequest

        function onActivated(): void {
            root.openRequestedStep();
        }
    }

    Connections {
        target: AppLauncher

        function onFailed(message: string): void {
            problem.text = message;
        }
    }

    Shortcut {
        enabled: !root.last
        sequences: [StandardKey.Forward]
        onActivated: root.forward()
    }

    Shortcut {
        enabled: !root.first
        sequences: [StandardKey.Back]
        onActivated: root.goTo(root.step - 1)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        StepIndicator {
            objectName: "indicator"
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Theme.spaceLg
            names: root.stepNames
            currentIndex: root.step
        }

        Item {
            id: stage

            readonly property StepPage page: stack.pageAt(root.step) as StepPage

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: page !== null && page.contentHeight > page.height

            Drop {
                diameter: root.width < 500 ? 40 : 92
                offset: root.width < 500 ? Qt.point(140, -110) : Qt.point(284, -58)
            }

            Drop {
                diameter: root.width < 500 ? 20 : 40
                offset: root.width < 500 ? Qt.point(100, -134) : Qt.point(218, -132)
            }

            Drop {
                diameter: root.width < 500 ? 28 : 60
                offset: root.width < 500 ? Qt.point(-138, -100) : Qt.point(-292, 126)
            }

            GlassSurface {
                id: pane

                readonly property rect goal: stage.page?.pane ?? Qt.rect(0, 0, 0, 0)
                property size stageSize
                property Item shownPage: null

                // Flows when the content changes and sticks to it when the
                // window is resized.
                function follow(): void {
                    const size = Qt.size(stage.width, stage.height);
                    const flows = shownPage !== null && size === stageSize;
                    stageSize = size;
                    shownPage = stage.page;
                    across.moveTo(goal.x, goal.x + goal.width, flows);
                    down.moveTo(goal.y, goal.y + goal.height, flows);
                }

                objectName: "pane"
                x: across.near
                y: down.near - (stage.page?.contentY ?? 0)
                width: across.far - across.near
                height: down.far - down.near
                radius: Math.min(height / 2, stage.page?.paneRadius ?? 0)
                elevation: 2
                interactive: true
                onGoalChanged: follow()

                Behavior on radius {
                    NumberAnimation {
                        duration: Theme.durationSlow
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: Theme.easeGlide
                    }
                }

                LiquidSpan {
                    id: across
                }

                LiquidSpan {
                    id: down
                }
            }

            NexusPageStack {
                id: stack

                objectName: "pages"
                anchors.fill: parent
                horizontal: true
                currentIndex: root.step

                GreetingPage {
                    id: greetingPage

                    live: root.live
                    installerFound: root.live && Setup.installed(root.installer)
                    onInstallRequested: root.open(root.installer)
                }

                LookPage {}

                ConnectPage {}

                ApplicationsPage {
                    storeFound: Setup.installed(root.store)
                    onStoreRequested: root.open(root.store)
                }

                TipsPage {
                    places: root.installed([
                        {
                            id: "io.github.davidgelmann.NexusControlCenter",
                            name: qsTr("Control Center"),
                            icon: "computer",
                            text: qsTr("See the state of this computer")
                        },
                        {
                            id: "io.github.davidgelmann.NexusTerminal",
                            name: qsTr("Terminal"),
                            icon: "utilities-terminal",
                            text: qsTr("Use the command line")
                        }
                    ])
                    onPlaceRequested: desktopId => root.open(desktopId)
                }

                DonePage {
                    id: donePage

                    places: root.installed([
                        {
                            id: "io.github.davidgelmann.NexusSettings",
                            name: qsTr("Settings"),
                            icon: "preferences-system",
                            text: qsTr("Sound, network, power")
                        },
                        {
                            id: "io.github.davidgelmann.NexusUpdateCenter",
                            name: qsTr("Update Center"),
                            icon: "system-software-update",
                            text: qsTr("Keep up to date")
                        },
                        {
                            id: "io.github.davidgelmann.NexusFiles",
                            name: qsTr("Files"),
                            icon: "system-file-manager",
                            text: qsTr("Browse your files")
                        }
                    ])
                    onPlaceRequested: desktopId => root.open(desktopId)
                }
            }
        }

        MessageBanner {
            id: problem

            objectName: "problem"
            Layout.fillWidth: true
            Layout.maximumWidth: 640
            Layout.alignment: Qt.AlignHCenter
            Layout.leftMargin: Theme.spaceMd
            Layout.rightMargin: Theme.spaceMd
            error: true
            onDismissed: text = ""
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: root.width < 500 ? Theme.spaceMd : Theme.spaceLg
            Layout.topMargin: Theme.spaceMd
            spacing: Theme.spaceSm

            NexusButton {
                objectName: "skipButton"
                visible: !root.last
                text: qsTr("Skip")
                Accessible.description: qsTr("Go to the last step")
                onClicked: root.goTo(root.stepIds.length - 1)
            }

            Item {
                Layout.fillWidth: true
            }

            NexusButton {
                id: backButton

                objectName: "backButton"
                visible: !root.first
                text: qsTr("Back")
                onClicked: root.goTo(root.step - 1)
            }

            NexusButton {
                id: nextButton

                objectName: "nextButton"
                Layout.minimumWidth: 96
                kind: NexusButton.Kind.Primary
                text: root.first ? qsTr("Get started") : root.last ? qsTr("Done") : qsTr("Next")
                onClicked: root.forward()
            }
        }
    }

    // Drops of glass beside the name. They run into the pane when the first
    // step is over and come out of it again on the way back. As solid circles
    // they would only look like spots, so they are left out without glass.
    component Drop: GlassSurface {
        required property int diameter
        // From the middle of the pane to the middle of the drop.
        required property point offset
        property real apart: root.first ? 1 : 0

        objectName: "glassDrop"
        // No text lies on a drop, so it can be clear. With the tint of a pane
        // it would look like a flat disc.
        tint: Qt.alpha(Theme.colors.glassTint, 0.12)
        x: (stage.width - width) / 2 + offset.x * apart
        y: (stack.pageAt(0) as StepPage).pane.y + (stack.pageAt(0) as StepPage).pane.height / 2 - height / 2 + offset.y * apart
        width: diameter * Math.max(0, Math.min(1, apart * 1.5))
        height: width
        radius: width / 2
        visible: apart > 0 && !solid

        // Light that falls in from above makes it round.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: width / 2
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: Qt.alpha(Theme.colors.glassRim, Theme.colors.glassRim.a * 0.22)
                }
                GradientStop {
                    position: 0.55
                    color: Qt.alpha(Theme.colors.glassRim, 0)
                }
            }
        }

        Behavior on apart {
            NumberAnimation {
                duration: Theme.durationSlow
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Theme.easeGlide
            }
        }
    }
}
