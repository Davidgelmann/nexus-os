import QtQuick
import QtTest
import Nexus.UI
import Nexus.Shell

TestCase {
    id: testCase

    name: "Theme"

    function channel(value: real): real {
        return value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4);
    }

    function luminance(c: color): real {
        return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b);
    }

    // WCAG 2 contrast ratio.
    function contrast(a: color, b: color): real {
        const first = luminance(a);
        const second = luminance(b);
        return (Math.max(first, second) + 0.05) / (Math.min(first, second) + 0.05);
    }

    // Colour of a translucent layer on an opaque one.
    function composite(layer: color, below: color): color {
        const mix = (over, under) => over * layer.a + under * (1 - layer.a);
        return Qt.rgba(mix(layer.r, below.r), mix(layer.g, below.g), mix(layer.b, below.b), 1);
    }

    function cleanup() {
        Theme.mode = Theme.Mode.System;
        Theme.reducedMotion = false;
    }

    function test_modeSelectsPalette() {
        Theme.mode = Theme.Mode.Light;
        verify(!Theme.dark);
        compare(Theme.colors, Theme.lightPalette);
        Theme.mode = Theme.Mode.Dark;
        verify(Theme.dark);
        compare(Theme.colors, Theme.darkPalette);
    }

    function test_modeMatchesStoredSetting() {
        compare(Number(AppearanceSettings.System), Theme.Mode.System);
        compare(Number(AppearanceSettings.Light), Theme.Mode.Light);
        compare(Number(AppearanceSettings.Dark), Theme.Mode.Dark);
    }

    function test_reducedMotionStopsAnimation() {
        verify(Theme.durationFast > 0);
        Theme.reducedMotion = true;
        compare(Theme.durationFast, 0);
        compare(Theme.durationNormal, 0);
        compare(Theme.durationSlow, 0);
    }

    function test_contrast_data() {
        const rows = [];
        const pairs = [["textPrimary", "background", 4.5], ["textPrimary", "surface", 4.5], ["textPrimary", "surfaceHover", 4.5], ["textSecondary", "background", 4.5], ["textSecondary", "surface", 4.5], ["accent", "accentSubtle", 4.5], ["onAccent", "accent", 4.5], ["onDanger", "danger", 4.5], ["danger", "surface", 4.5], ["controlBorder", "surface", 3], ["focus", "background", 3], ["focus", "surface", 3]];
        for (const mode of ["lightPalette", "darkPalette"])
            for (const [front, back, minimum] of pairs)
                rows.push({
                    tag: `${mode}: ${front} on ${back}`,
                    palette: mode,
                    front: front,
                    back: back,
                    minimum: minimum
                });
        return rows;
    }

    // Text sits on the wallpaper itself and on glass above any part of it.
    function test_contrastOnWallpaper_data() {
        const rows = [];
        for (const mode of ["lightPalette", "darkPalette"])
            for (const front of ["textPrimary", "textSecondary"])
                for (const wallpaper of ["wallpaperBase", "wallpaperPrimary", "wallpaperSecondary", "wallpaperHighlight"])
                    for (const glass of [false, true])
                        rows.push({
                            tag: `${mode}: ${front} on ${glass ? "glass over " : ""}${wallpaper}`,
                            palette: mode,
                            front: front,
                            wallpaper: wallpaper,
                            glass: glass
                        });
        return rows;
    }

    function test_contrastOnWallpaper(data) {
        const palette = Theme[data.palette];
        const wallpaper = palette[data.wallpaper];
        const back = data.glass ? composite(palette.glassTint, wallpaper) : wallpaper;
        const ratio = contrast(palette[data.front], back);
        verify(ratio >= 4.5, `ratio is ${ratio.toFixed(2)}, needs 4.5`);
    }

    function test_contrast(data) {
        const palette = Theme[data.palette];
        const ratio = contrast(palette[data.front], palette[data.back]);
        verify(ratio >= data.minimum, `ratio is ${ratio.toFixed(2)}, needs ${data.minimum}`);
    }
}
