// The desktop of a new user: Plasma's standard panel with the NEXUS launcher
// icon. Copyright 2026 NEXUS OS contributors. Licence: GPL-3.0-or-later
loadTemplate("org.kde.plasma.desktop.defaultPanel")

for (const panel of panels()) {
    for (const launcher of panel.widgets("org.kde.plasma.kickoff")) {
        launcher.currentConfigGroup = ["General"]
        launcher.writeConfig("icon", "nexus-logo")
    }
}

for (const desktop of desktopsForActivity(currentActivity())) {
    desktop.wallpaperPlugin = "org.kde.image"
}
