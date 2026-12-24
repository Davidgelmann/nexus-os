pragma Singleton

import QtQml

// Texts for the checks of the Gaming service.
QtObject {
    id: root

    // For each check: its name, and one sentence for each state.
    readonly property var texts: ({
            "graphics-driver": {
                title: qsTr("Graphics driver"),
                good: qsTr("The graphics card has a driver for games."),
                advice: qsTr("The driver in use shows the desktop, but games are slow or do not start. The maker's driver is better for them."),
                problem: qsTr("The graphics card has no driver, so games cannot use it.")
            },
            "vulkan": {
                title: qsTr("Vulkan"),
                good: qsTr("Games can draw with the graphics card."),
                advice: qsTr("It works, but the newest version of Proton wants a newer graphics driver."),
                problem: qsTr("Proton needs Vulkan 1.3 on the graphics card. Without it, most Windows games do not start.")
            },
            "vulkan-32bit": {
                title: qsTr("Vulkan for 32-bit games"),
                good: qsTr("Older games can use the graphics card too."),
                advice: qsTr("The 32-bit graphics driver is missing. Many older games need it."),
                problem: qsTr("The 32-bit graphics driver is missing. Many older games need it.")
            },
            "architecture-32bit": {
                title: qsTr("32-bit programs"),
                good: qsTr("They can be installed. Steam needs some."),
                advice: qsTr("The system does not accept them, but Steam needs some."),
                problem: qsTr("The system does not accept them, but Steam needs some.")
            },
            "steam": {
                title: qsTr("Steam"),
                good: qsTr("It is installed. It starts games and brings Proton, which runs Windows games."),
                advice: qsTr("It is not installed. It starts games and brings Proton, which runs Windows games."),
                problem: qsTr("It is not installed. It starts games and brings Proton, which runs Windows games.")
            },
            "controllers": {
                title: qsTr("Controllers"),
                good: qsTr("Steam may use the controllers that you connect."),
                advice: qsTr("Steam may not use every controller yet."),
                problem: qsTr("Steam may not use controllers yet.")
            },
            "gamemode": {
                title: qsTr("GameMode"),
                good: qsTr("The computer can give a running game more power."),
                advice: qsTr("It is not installed. It gives a running game more power."),
                problem: qsTr("It is not installed. It gives a running game more power.")
            },
            "overlay": {
                title: qsTr("Performance display (MangoHud)"),
                good: qsTr("Frame rate and load can be shown inside a game."),
                advice: qsTr("It is not installed. It shows frame rate and load inside a game."),
                problem: qsTr("It is not installed. It shows frame rate and load inside a game.")
            },
            "ntsync": {
                title: qsTr("Fast synchronisation (NTSYNC)"),
                good: qsTr("The kernel helps Proton with games that do many things at once."),
                advice: qsTr("It is not in use. Games run without it, but some of them slower."),
                problem: qsTr("It is not in use. Games run without it, but some of them slower.")
            },
            "memory-maps": {
                title: qsTr("Memory areas"),
                good: qsTr("A game may use as many as large games need."),
                advice: qsTr("The limit is low, so some large games can crash."),
                problem: qsTr("The limit is low, so some large games can crash.")
            }
        })

    function title(check: var): string {
        return texts[check.id]?.title ?? check.message;
    }

    function description(check: var): string {
        const known = texts[check.id];
        // A newer service can have checks that this program does not know. Their
        // message is the title already.
        const base = known ? known[check.state] ?? "" : "";
        if (check.action === "restart")
            return qsTr("Ready after a restart. Save your work, then restart from the power menu.");
        if (check.state === "unknown")
            return qsTr("This could not be checked.");
        return base || (known ? check.message : "");
    }

    // What the check says, for people who do not see the symbol.
    function stateName(state: string): string {
        switch (state) {
        case "good":
            return qsTr("In order");
        case "advice":
            return qsTr("Can be better");
        case "problem":
            return qsTr("Problem");
        default:
            return qsTr("Not known");
        }
    }

    function symbol(state: string): string {
        switch (state) {
        case "good":
            return "checkmark-symbolic";
        case "advice":
            return "help-about-symbolic";
        case "problem":
            return "dialog-warning-symbolic";
        default:
            return "help-contextual-symbolic";
        }
    }

    // Label of the button, or empty when there is nothing to press.
    function actionLabel(action: string): string {
        switch (action) {
        case "install":
            return qsTr("Install");
        case "install-driver":
            return qsTr("Look for drivers");
        case "update":
            return qsTr("Look for updates");
        default:
            return "";
        }
    }
}
