pragma Singleton

import QtQml

// Texts for numbers, times and errors.
QtObject {
    // What the values of a graph are.
    enum Unit {
        Share,
        Rate,
        Celsius
    }

    function value(number: real, unit: int): string {
        switch (unit) {
        case Format.Unit.Rate:
            return rate(number);
        case Format.Unit.Celsius:
            return celsius(number);
        default:
            return percent(number);
        }
    }

    function percent(share: real): string {
        return qsTr("%1 %").arg(Math.round(share * 100));
    }

    // One decimal below 10 %, where the differences between programs are.
    function finePercent(share: real): string {
        const value = share * 100;
        return qsTr("%1 %").arg(Qt.locale().toString(value, "f", value < 9.95 ? 1 : 0));
    }

    // "16.0 GB" is "16 GB".
    function trimmed(size: string): string {
        return size.replace(/[.,]0(?=\s)/, "");
    }

    // Disks and files, 1 kB = 1000 bytes.
    function size(bytes: real): string {
        return trimmed(Qt.locale().formattedDataSize(bytes, bytes < 1e9 ? 0 : 1, Locale.DataSizeSIFormat));
    }

    // Memory, 1 kB = 1024 bytes, as it is sold.
    function memory(bytes: real): string {
        return trimmed(Qt.locale().formattedDataSize(bytes, bytes < 1073741824 ? 0 : 1, Locale.DataSizeTraditionalFormat));
    }

    function rate(bytes: real): string {
        return qsTr("%1/s").arg(trimmed(Qt.locale().formattedDataSize(bytes, bytes < 1e6 ? 0 : 1, Locale.DataSizeSIFormat)));
    }

    function celsius(value: real): string {
        return qsTr("%1 °C").arg(Math.round(value));
    }

    function duration(seconds: real): string {
        const minutes = Math.floor(seconds / 60);
        const hours = Math.floor(minutes / 60);
        const days = Math.floor(hours / 24);
        if (days > 0)
            return qsTr("%1 d %2 h").arg(days).arg(hours % 24);
        if (hours > 0)
            return qsTr("%1 h %2 min").arg(hours).arg(minutes % 60);
        return qsTr("%1 min").arg(Math.max(1, minutes));
    }

    function date(unixTime: real): string {
        return new Date(unixTime * 1000).toLocaleString(Qt.locale(), Locale.ShortFormat);
    }

    // The next 1, 2 or 5 times a power of ten above all values, so the scale of
    // a graph changes rarely and has a round label.
    function roundedMaximum(values: list<real>, least: real): real {
        const highest = values.reduce((a, b) => Math.max(a, b), least);
        const power = Math.pow(10, Math.floor(Math.log10(highest)));
        const steps = [1, 2, 5, 10].map(step => step * power);
        return steps.find(step => step >= highest * 0.999) ?? highest;
    }

    // Text for an error of NexusService.call(). `what` says what did not work.
    function problem(what: string, name: string, message: string): string {
        switch (name) {
        case "NotAuthorized":
            return qsTr("%1 Permission was not given.").arg(what);
        case "Cancelled":
            return qsTr("%1 It was cancelled.").arg(what);
        case "Busy":
            return qsTr("%1 Something else is running. Try again in a moment.").arg(what);
        case "NotAvailable":
        case "ServiceUnknown":
            return qsTr("%1 The service does not answer.").arg(what);
        default:
            return message.length > 0 ? what + " " + message : what;
        }
    }
}
