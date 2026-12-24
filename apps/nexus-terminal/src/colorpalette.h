#pragma once

#include <QColor>

#include <array>
#include <cstdint>

namespace terminal
{

/// Colour as a program asked for it. The palette turns it into a real one when
/// it is drawn, so old lines follow a change of the theme.
struct CellColor {
    enum class Kind : std::uint8_t {
        Default,
        Indexed,
        Rgb,
    };
    Kind kind = Kind::Default;
    /// The index for Kind::Indexed.
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;

    bool operator==(const CellColor &) const = default;
};

/// The 256 colours of the terminal for the light or the dark theme.
class ColorPalette
{
public:
    static constexpr double ContrastOnPane = 4.5;
    static constexpr double ContrastOnColor = 3.0;

    explicit ColorPalette(bool dark = false)
        : m_dark(dark)
    {
    }

    /// `fallback` is used for Kind::Default.
    [[nodiscard]] QRgb text(CellColor color, QRgb fallback) const;
    /// The first 8 colours are darker behind text than as text in the dark
    /// theme, because programs combine them with white.
    [[nodiscard]] QRgb fill(CellColor color, QRgb fallback) const;

    /// WCAG 2 contrast ratio, 1 to 21.
    [[nodiscard]] static double contrast(QRgb first, QRgb second);
    /// `text`, moved towards black or white until it can be read on `fill`.
    [[nodiscard]] static QRgb readable(QRgb text, QRgb fill, double ratio);

private:
    bool m_dark;
};

} // namespace terminal
