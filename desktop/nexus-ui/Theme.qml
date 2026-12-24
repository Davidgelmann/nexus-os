pragma Singleton

import QtQuick

// Single source of design tokens. See docs/DESIGN_SYSTEM.md.
QtObject {
    id: theme

    enum Mode {
        System,
        Light,
        Dark
    }

    property int mode: Theme.Mode.System
    property bool reducedMotion: false
    property bool reducedTransparency: false

    readonly property bool dark: mode === Theme.Mode.Dark || (mode === Theme.Mode.System && Application.styleHints.colorScheme === Qt.ColorScheme.Dark)
    readonly property ThemePalette colors: dark ? darkPalette : lightPalette

    readonly property ThemePalette lightPalette: LightPalette {}
    readonly property ThemePalette darkPalette: DarkPalette {}

    // Spacing follows a 4 px grid.
    readonly property int spaceXs: 4
    readonly property int spaceSm: 8
    readonly property int spaceMd: 16
    readonly property int spaceLg: 24
    readonly property int spaceXl: 40

    readonly property int radiusSm: 6
    readonly property int radiusMd: 10
    readonly property int radiusLg: 16
    readonly property int radiusXl: 24

    readonly property int controlHeight: 40

    // Qt substitutes the system font when Inter is not installed.
    readonly property string fontFamily: "Inter"
    readonly property int fontCaption: 12
    readonly property int fontBody: 14
    readonly property int fontHeading: 18
    readonly property int fontTitle: 28
    readonly property int fontDisplay: 64

    readonly property int durationFast: reducedMotion ? 0 : 120
    readonly property int durationNormal: reducedMotion ? 0 : 200
    readonly property int durationSlow: reducedMotion ? 0 : 420

    // Bezier curves for Easing.BezierSpline. `easeGlide` leaves gently and settles
    // softly. `easeSpring` passes its target slightly before it settles.
    readonly property list<real> easeGlide: [0.4, 0.1, 0.1, 1, 1, 1]
    readonly property list<real> easeSpring: [0.3, 1.4, 0.5, 1, 1, 1]
}
