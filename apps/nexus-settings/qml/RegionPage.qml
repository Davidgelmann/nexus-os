import QtQuick
import QtQuick.Layouts
import Nexus.UI
import Nexus.AppKit
import Nexus.Settings

NexusPage {
    id: root

    property string error

    function readOnce(): void {
        if (visible)
            locales.loadLocales();
    }

    function updateClock(): void {
        clock.text = time.timeText();
        calendar.text = time.dateText();
    }

    objectName: "regionPage"
    title: qsTr("Date, time and language")
    onVisibleChanged: readOnce()
    Component.onCompleted: readOnce()

    TimeSettings {
        id: time

        onFailed: message => {
            root.error = message;
            // Without the list there is nothing to wait for.
            if (timeZones.length === 0)
                zonePicker.close();
        }
        onValuesChanged: root.updateClock()
    }

    LocaleSettings {
        id: locales

        onFailed: message => root.error = message
    }

    Timer {
        interval: 1000
        repeat: true
        running: root.visible
        triggeredOnStart: true
        onTriggered: root.updateClock()
    }

    MessageBanner {
        Layout.fillWidth: true
        error: true
        text: root.error
        onDismissed: root.error = ""
    }

    NexusCard {
        Layout.fillWidth: true

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            NexusLabel {
                id: clock

                Layout.fillWidth: true
                font.pixelSize: 44
                role: NexusLabel.Role.Display
            }

            NexusLabel {
                id: calendar

                Layout.fillWidth: true
                role: NexusLabel.Role.Secondary
            }
        }

        MessageBanner {
            objectName: "timeUnavailable"
            Layout.fillWidth: true
            dismissible: false
            text: time.unavailable ? qsTr("The system's time service does not answer, so date and time cannot be changed here.") : ""
        }

        ToggleRow {
            visible: time.ready
            enabled: time.canBeAutomatic && !time.busy
            switchName: "automaticTime"
            text: qsTr("Set the time automatically")
            description: !time.canBeAutomatic ? qsTr("No program that asks for the time on the internet is installed.") : !time.automatic ? qsTr("Uses the internet.") : time.synchronized ? qsTr("Uses the internet. The clock is right.") : qsTr("Uses the internet. The clock was not compared yet.")
            value: time.automatic
            onEdited: on => time.setAutomatic(on)
        }

        SettingRow {
            Layout.fillWidth: true
            visible: time.ready && !time.automatic
            text: qsTr("Date and time")

            NexusButton {
                objectName: "setClock"
                enabled: !time.busy
                text: qsTr("Set…")
                onClicked: {
                    dateField.text = time.isoDate();
                    timeField.text = time.isoTime();
                    clockDialog.show();
                }
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: time.ready
            text: qsTr("Time zone")
            description: time.timeZone.replace(/_/g, " ")

            NexusButton {
                objectName: "chooseTimeZone"
                enabled: !time.busy
                text: qsTr("Change…")
                onClicked: {
                    time.loadTimeZones();
                    zonePicker.ask();
                }
            }
        }
    }

    ConnectCard {
        title: qsTr("Language and formats")
        description: locales.ready ? qsTr("Changes take effect when you log in the next time. They apply to everyone who uses this computer.") : ""

        MessageBanner {
            objectName: "localeUnavailable"
            Layout.fillWidth: true
            dismissible: false
            text: locales.unavailable ? qsTr("The system's language service does not answer, so the language cannot be changed here.") : ""
        }

        SettingRow {
            Layout.fillWidth: true
            visible: locales.ready
            text: qsTr("Language")
            description: locales.language.length > 0 ? locales.describe(locales.language) : qsTr("Not set")

            NexusButton {
                objectName: "chooseLanguage"
                enabled: !locales.busy
                text: qsTr("Change…")
                onClicked: languagePicker.ask()
            }
        }

        SettingRow {
            Layout.fillWidth: true
            visible: locales.ready
            text: qsTr("Formats")
            description: locales.formats.length > 0 ? locales.describe(locales.formats) + "\n" + locales.example(locales.formats) : qsTr("Not set")

            NexusButton {
                objectName: "chooseFormats"
                enabled: !locales.busy
                text: qsTr("Change…")
                onClicked: formatsPicker.ask()
            }
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: locales.ready
            role: NexusLabel.Role.Secondary
            font.pixelSize: Theme.fontCaption
            text: qsTr("The lists show the languages that are installed.")
        }
    }

    NexusDialog {
        id: clockDialog

        title: qsTr("Set date and time")
        confirmText: qsTr("Set")
        confirmEnabled: time.isValidClock(dateField.text, timeField.text)
        preferredWidth: 360
        onAccepted: time.setClock(dateField.text, timeField.text)

        NexusLabel {
            Layout.fillWidth: true
            text: qsTr("Date, for example 2026-12-24")
        }

        NexusTextField {
            id: dateField

            objectName: "clockDate"
            Layout.fillWidth: true
            placeholderText: qsTr("Date")
            invalid: !time.isValidClock(text, "00:00")
            onAccepted: clockDialog.accept()
        }

        NexusLabel {
            Layout.fillWidth: true
            text: qsTr("Time, for example 18:30")
        }

        NexusTextField {
            id: timeField

            objectName: "clockTime"
            Layout.fillWidth: true
            placeholderText: qsTr("Time")
            invalid: !time.isValidClock("2000-01-01", text)
            onAccepted: clockDialog.accept()
        }
    }

    PickerDialog {
        id: zonePicker

        title: qsTr("Time zone")
        placeholder: qsTr("Search a city")
        options: time.timeZones
        loading: time.timeZones.length === 0
        currentValue: time.timeZone
        onPicked: value => time.setTimeZone(value)
    }

    PickerDialog {
        id: languagePicker

        title: qsTr("Language")
        placeholder: qsTr("Search languages")
        options: locales.locales
        currentValue: locales.language
        onPicked: value => locales.setLanguage(value)
    }

    PickerDialog {
        id: formatsPicker

        title: qsTr("Formats of dates, numbers and money")
        placeholder: qsTr("Search languages and countries")
        options: locales.locales
        currentValue: locales.formats
        onPicked: value => locales.setFormats(value)
    }
}
