#pragma once

#include <QList>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

struct DisplayMode {
    QString id;
    /// Pixels before rotation.
    QSize size;
    double refreshRate = 60;

    bool operator==(const DisplayMode &) const = default;
};

/// One connected display and how it is used.
struct DisplayState {
    int id = 0;
    /// Connector, for example "DP-1".
    QString name;
    /// Maker and model, or empty.
    QString description;
    bool enabled = false;
    bool primary = false;
    /// Upper left corner on the desktop, in logical pixels.
    QPoint position;
    QString modeId;
    double scale = 1;
    /// Value of KScreen::Output::Rotation: 1, 2, 4 and 8 for 0 to 270 degrees.
    int rotation = 1;
    /// Shows the picture of the display with this id. 0: its own.
    int mirrorOf = 0;
    QList<DisplayMode> modes;

    bool operator==(const DisplayState &) const = default;

    /// The mode in use, or null.
    [[nodiscard]] const DisplayMode *mode() const;
    /// Place and size on the desktop, after rotation and scale.
    [[nodiscard]] QRect geometry() const;
    /// Takes part in the arrangement.
    [[nodiscard]] bool isPlaced() const { return enabled && mirrorOf == 0 && mode() != nullptr; }
};

using DisplayConfig = QList<DisplayState>;

/// Displays must touch each other and must not overlap, or the pointer could
/// not move between them.
namespace arrangement
{

/// Closes gaps and overlaps, starting from the primary display, and moves the
/// upper left corner of the desktop to 0, 0.
[[nodiscard]] DisplayConfig arranged(DisplayConfig config);
/// Moves one display to the free place that is nearest to `position`. The
/// other displays stay.
[[nodiscard]] DisplayConfig moved(DisplayConfig config, int id, QPoint position);
/// Makes room when display `id` changed its size from `before`.
[[nodiscard]] DisplayConfig resized(DisplayConfig config, int id, const QRect &before);

} // namespace arrangement
