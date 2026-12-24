pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    readonly property var outputs: audio.list("Outputs")
    readonly property var inputs: audio.list("Inputs")
    readonly property var streams: audio.list("Streams")
    // Something else may have set a volume above 100 % already.
    readonly property bool amplified: allowAmplification || audio.number("Volume") > 1.005
    property bool allowAmplification: false

    // As texts they only change when the choices do, not with every volume. New
    // options would take the keyboard focus from an open menu.
    readonly property string outputChoices: choices(outputs)
    readonly property string inputChoices: choices(inputs)
    readonly property var outputOptions: JSON.parse(outputChoices)
    readonly property var inputOptions: JSON.parse(inputChoices)

    function choices(devices: var): string {
        return JSON.stringify(devices.map(device => ({
                    value: device.name,
                    label: device.description.length > 0 ? device.description : device.name
                })));
    }

    function defaultName(devices: var): string {
        return devices.find(device => device.default)?.name ?? "";
    }

    function setDefault(kind: string, name: string): void {
        audio.run("SetDefault", [kind, name], qsTr("The device was not changed."), null);
    }

    objectName: "soundPage"
    title: qsTr("Sound")

    ServiceClient {
        id: audio

        service: "Audio"
    }

    MessageBanner {
        objectName: "soundError"
        Layout.fillWidth: true
        error: true
        text: audio.error
        onDismissed: audio.error = ""
    }

    ServiceNotice {
        client: audio
        symbol: "audio-volume-muted-symbolic"
        missingText: qsTr("Volume and sound devices cannot be changed.")
        unavailableTitle: qsTr("The sound server is not running")
        unavailableText: qsTr("NEXUS plays sound through PipeWire. The settings appear here when it runs again.")
    }

    ConnectCard {
        objectName: "outputCard"
        visible: audio.available
        title: qsTr("Output")

        NexusLabel {
            objectName: "noOutput"
            Layout.fillWidth: true
            visible: root.outputs.length === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("No speakers or headphones found. Plug some in, or pair them on the Bluetooth page.")
        }

        NexusSelect {
            objectName: "outputDevice"
            Layout.fillWidth: true
            visible: root.outputs.length > 0
            accessibleName: qsTr("Output device")
            options: root.outputOptions
            currentValue: root.defaultName(root.outputs)
            onSelected: value => root.setDefault("output", value)
        }

        VolumeRow {
            objectName: "outputVolume"
            visible: root.outputs.length > 0
            service: audio
            subject: qsTr("output")
            volume: audio.number("Volume")
            muted: audio.flag("Muted")
            maximum: root.amplified ? 1.5 : 1
            onVolumeEdited: volume => audio.write("Volume", volume)
            onMuteEdited: muted => audio.write("Muted", muted)
        }

        SwitchRow {
            switchName: "amplifySwitch"
            visible: root.outputs.length > 0
            service: audio
            serviceValue: root.amplified
            text: qsTr("Allow volume above 100 %")
            description: qsTr("Makes quiet recordings louder, but the sound can be distorted")
            onEdited: on => {
                root.allowAmplification = on;
                if (!on && audio.number("Volume") > 1)
                    audio.write("Volume", 1);
            }
        }
    }

    ConnectCard {
        objectName: "inputCard"
        visible: audio.available
        title: qsTr("Input")

        NexusLabel {
            objectName: "noInput"
            Layout.fillWidth: true
            visible: root.inputs.length === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("No microphone found.")
        }

        NexusSelect {
            objectName: "inputDevice"
            Layout.fillWidth: true
            visible: root.inputs.length > 0
            accessibleName: qsTr("Input device")
            options: root.inputOptions
            currentValue: root.defaultName(root.inputs)
            onSelected: value => root.setDefault("input", value)
        }

        VolumeRow {
            objectName: "inputVolume"
            visible: root.inputs.length > 0
            service: audio
            subject: qsTr("microphone")
            microphone: true
            volume: audio.number("InputVolume")
            muted: audio.flag("InputMuted")
            onVolumeEdited: volume => audio.write("InputVolume", volume)
            onMuteEdited: muted => audio.write("InputMuted", muted)
        }
    }

    ConnectCard {
        objectName: "streamCard"
        visible: audio.available
        title: qsTr("Applications")

        NexusLabel {
            objectName: "noStreams"
            Layout.fillWidth: true
            visible: root.streams.length === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("No application is playing or recording sound right now.")
        }

        Repeater {
            model: KeyedListModel {
                key: "id"
                rows: root.streams
            }

            ColumnLayout {
                id: stream

                required property var entry
                readonly property bool capture: entry.direction === "capture"
                readonly property string application: entry.application.length > 0 ? entry.application : qsTr("Unknown application")
                readonly property var targets: capture ? root.inputOptions : root.outputOptions

                objectName: "stream:" + entry.id
                Layout.fillWidth: true
                spacing: Theme.spaceXs

                GridLayout {
                    Layout.fillWidth: true
                    columns: width < 460 ? 1 : 2
                    columnSpacing: Theme.spaceMd
                    rowSpacing: Theme.spaceSm

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Image {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            source: "image://icon/" + encodeURIComponent(stream.entry.icon.length > 0 ? stream.entry.icon : "applications-multimedia")
                            sourceSize: Qt.size(Math.ceil(32 * Screen.devicePixelRatio), Math.ceil(32 * Screen.devicePixelRatio))
                            Accessible.ignored: true
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            NexusLabel {
                                Layout.fillWidth: true
                                text: stream.application
                                elide: Text.ElideRight
                                wrapMode: Text.NoWrap
                            }

                            NexusLabel {
                                Layout.fillWidth: true
                                role: NexusLabel.Role.Secondary
                                font.pixelSize: Theme.fontCaption
                                text: {
                                    const action = stream.capture ? qsTr("Recording") : qsTr("Playing");
                                    return stream.entry.title.length > 0 ? action + ": " + stream.entry.title : action;
                                }
                                elide: Text.ElideRight
                                wrapMode: Text.NoWrap
                            }
                        }
                    }

                    NexusSelect {
                        objectName: "streamDevice"
                        Layout.fillWidth: parent.columns === 1
                        // One device is no choice.
                        visible: stream.targets.length > 1
                        accessibleName: qsTr("Device for %1").arg(stream.application)
                        options: stream.targets
                        currentValue: stream.entry.device
                        onSelected: value => audio.run("MoveStream", [stream.entry.direction, stream.entry.id, value], qsTr("%1 still uses the previous device.").arg(stream.application), null)
                    }
                }

                VolumeRow {
                    service: audio
                    subject: stream.application
                    microphone: stream.capture
                    volume: stream.entry.volume
                    muted: stream.entry.muted
                    maximum: volume > 1.005 ? 1.5 : 1
                    onVolumeEdited: volume => audio.run("SetVolume", [stream.entry.direction, stream.entry.id, volume], qsTr("The volume was not changed."), null)
                    onMuteEdited: muted => audio.run("SetMuted", [stream.entry.direction, stream.entry.id, muted], qsTr("The volume was not changed."), null)
                }
            }
        }
    }
}
