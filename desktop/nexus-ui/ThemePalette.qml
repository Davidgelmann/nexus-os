import QtQuick

// Contract for a colour palette. Every palette must set every role, so a
// missing colour is a load error instead of a silent fallback.
QtObject {
    required property color background
    required property color surface
    required property color surfaceHover
    required property color border
    required property color controlBorder
    required property color textPrimary
    required property color textSecondary
    required property color accent
    required property color onAccent
    required property color accentSubtle
    required property color focus
    // Errors and actions that delete something.
    required property color danger
    required property color onDanger

    // Glass. The tint's alpha decides how much of the backdrop shows through,
    // so it also decides whether text on glass stays readable.
    required property color glassTint
    required property color glassRim
    required property color glassShadow

    // Wallpaper. The first colour is the ground, the others are the ribbons.
    required property color wallpaperBase
    required property color wallpaperPrimary
    required property color wallpaperSecondary
    required property color wallpaperHighlight
}
