pragma Singleton

import QtQuick

// Words that more than one page needs.
QtObject {
    id: root

    function count(number: int, one: string, many: string): string {
        return number === 1 ? one : many.replace("%1", number.toLocaleString(Qt.locale(), "f", 0));
    }

    function packages(number: int): string {
        return count(number, qsTr("1 package"), qsTr("%1 packages"));
    }

    // "5 minutes ago". Both are Unix times in seconds.
    function ago(time: real, now: real): string {
        const seconds = now - time;
        if (seconds < 60)
            return qsTr("just now");
        const minutes = Math.floor(seconds / 60);
        if (minutes < 60)
            return count(minutes, qsTr("1 minute ago"), qsTr("%1 minutes ago"));
        const hours = Math.floor(minutes / 60);
        if (hours < 24)
            return count(hours, qsTr("1 hour ago"), qsTr("%1 hours ago"));
        return count(Math.floor(hours / 24), qsTr("1 day ago"), qsTr("%1 days ago"));
    }

    function daysBetween(earlier: date, later: date): int {
        const start = day => Date.UTC(day.getFullYear(), day.getMonth(), day.getDate());
        return Math.round((start(later) - start(earlier)) / 86400000);
    }

    // Heading for a day given as "2026-12-23".
    function day(iso: string): string {
        const parts = iso.split("-").map(Number);
        const date = new Date(parts[0], parts[1] - 1, parts[2]);
        const age = daysBetween(date, new Date());
        if (age === 0)
            return qsTr("Today");
        if (age === 1)
            return qsTr("Yesterday");
        return date.toLocaleDateString(Qt.locale(), Locale.LongFormat);
    }

    function moment(time: real): string {
        return new Date(time * 1000).toLocaleString(Qt.locale(), Locale.ShortFormat);
    }

    function size(bytes: real): string {
        return Qt.locale().formattedDataSize(bytes, 1, Locale.DataSizeSIFormat);
    }

    // The words of the services Updates and Flatpak for the step they are in.
    function stage(text: string): string {
        const known = {
            "waiting": qsTr("Waiting for other programs"),
            "authorizing": qsTr("Waiting for your password"),
            "preparing": qsTr("Getting ready"),
            "refreshing": qsTr("Reading package lists"),
            "downloading": qsTr("Downloading"),
            "verifying": qsTr("Checking the downloads"),
            "installing": qsTr("Installing"),
            "updating": qsTr("Updating"),
            "removing": qsTr("Removing"),
            "cancelling": qsTr("Stopping"),
            "finishing": qsTr("Finishing")
        };
        const word = text.trim();
        return known[word.toLowerCase()] ?? word.charAt(0).toUpperCase() + word.slice(1).replace(/-/g, " ");
    }

    // What to do about an error. Empty when only the action itself can say it.
    function advice(errorName: string): string {
        switch (errorName) {
        case "NotAuthorized":
            return qsTr("Permission was not given, so nothing was changed. Try again and confirm with your password.");
        case "Busy":
            return qsTr("Another program is installing software right now. Wait until it is done, then try again.");
        case "Interrupted":
            return qsTr("The service stopped before it reported a result, so the work may be incomplete. Check again to see what is left.");
        case "NotAvailable":
        case "ServiceUnknown":
        case "NoReply":
        case "Disconnected":
            return qsTr("The service does not answer. Try again in a moment, or restart the computer if this stays.");
        default:
            return "";
        }
    }
}
