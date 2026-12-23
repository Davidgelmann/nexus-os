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
}
