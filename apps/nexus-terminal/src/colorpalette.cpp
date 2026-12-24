#include "colorpalette.h"

#include <algorithm>
#include <cmath>

namespace
{

using Table = std::array<QRgb, 16>;

constexpr Table LightText = {0xff12191c, 0xffb3261e, 0xff1f7a3d, 0xff8a5a00, 0xff1f5fbf, 0xff8e3a9d,
                             0xff0b6e69, 0xffc5ced2, 0xff5c6a70, 0xffc5332a, 0xff24793f, 0xff8f5f00,
                             0xff2767c9, 0xff9c42ab, 0xff0d7078, 0xffffffff};
constexpr Table DarkText = {0xff2c383d, 0xffff8f8a, 0xff7fd99a, 0xffe8c26a, 0xff86b6ff, 0xffd7a6f2,
                            0xff56cfc4, 0xffcdd7da, 0xff87979e, 0xffffb0ac, 0xffa5ebb8, 0xfff5d88f,
                            0xffaeceff, 0xffe7c6fa, 0xff8be6dd, 0xffffffff};
constexpr Table DarkFill = {0xff2c383d, 0xff8c2f2b, 0xff1f6b3c, 0xff7a5a12, 0xff234f8f, 0xff6b3d85,
                            0xff0f625d, 0xffcdd7da, 0xff87979e, 0xffffb0ac, 0xffa5ebb8, 0xfff5d88f,
                            0xffaeceff, 0xffe7c6fa, 0xff8be6dd, 0xffffffff};

// Colours 16 to 255 are the same in every terminal: a cube and a grey ramp.
QRgb fixedColor(int index)
{
    if (index >= 232) {
        const int level = 8 + (index - 232) * 10;
        return qRgb(level, level, level);
    }
    const auto level = [](int step) { return step == 0 ? 0 : 55 + 40 * step; };
    const int cube = index - 16;
    return qRgb(level(cube / 36), level(cube / 6 % 6), level(cube % 6));
}

QRgb resolve(terminal::CellColor color, QRgb fallback, const Table &table)
{
    switch (color.kind) {
    case terminal::CellColor::Kind::Indexed:
        return color.red < table.size() ? table[color.red] : fixedColor(color.red);
    case terminal::CellColor::Kind::Rgb:
        return qRgb(color.red, color.green, color.blue);
    case terminal::CellColor::Kind::Default:
        break;
    }
    return fallback;
}

double luminance(QRgb color)
{
    const auto linear = [](int channel) {
        const double value = channel / 255.0;
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(qRed(color)) + 0.7152 * linear(qGreen(color)) + 0.0722 * linear(qBlue(color));
}

double ratioOf(double first, double second)
{
    return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
}

} // namespace

QRgb terminal::ColorPalette::text(CellColor color, QRgb fallback) const
{
    return resolve(color, fallback, m_dark ? DarkText : LightText);
}

QRgb terminal::ColorPalette::fill(CellColor color, QRgb fallback) const
{
    return resolve(color, fallback, m_dark ? DarkFill : LightText);
}

double terminal::ColorPalette::contrast(QRgb first, QRgb second)
{
    return ratioOf(luminance(first), luminance(second));
}

QRgb terminal::ColorPalette::readable(QRgb text, QRgb fill, double ratio)
{
    const double ground = luminance(fill);
    if (ratioOf(luminance(text), ground) >= ratio) {
        return text;
    }
    const int goal = ratioOf(ground, 0) > ratioOf(ground, 1) ? 0 : 255;
    QRgb result = text;
    for (int step = 1; step <= 10; ++step) {
        const auto mix = [step, goal](int channel) { return channel + (goal - channel) * step / 10; };
        result = qRgb(mix(qRed(text)), mix(qGreen(text)), mix(qBlue(text)));
        if (ratioOf(luminance(result), ground) >= ratio) {
            break;
        }
    }
    return result;
}
