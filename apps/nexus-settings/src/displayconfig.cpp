#include "displayconfig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace
{

// Edges closer than this line up when a display is moved.
constexpr int SnapDistance = 60;

bool touches(const QRect &one, const QRect &other)
{
    // Grown by a pixel the rectangles meet, but not only at a corner.
    return !one.intersects(other) &&
           (one.adjusted(-1, 0, 1, 0).intersects(other) || one.adjusted(0, -1, 0, 1).intersects(other));
}

bool fits(const QRect &wanted, const QList<QRect> &others)
{
    const auto overlaps = [&](const QRect &other) { return wanted.intersects(other); };
    const auto meets = [&](const QRect &other) { return touches(wanted, other); };
    return others.isEmpty() || (std::ranges::none_of(others, overlaps) && std::ranges::any_of(others, meets));
}

/// Coordinate along a shared edge. Keeps some contact with the other display
/// and lines up the near or far edges if they almost do.
int along(int wanted, int length, int otherStart, int otherLength)
{
    const int contact = std::min(length, otherLength) / 4;
    const int value = std::clamp(wanted, otherStart - length + contact, otherStart + otherLength - contact);
    const int farAligned = otherStart + otherLength - length;
    if (std::abs(value - otherStart) <= SnapDistance) {
        return otherStart;
    }
    return std::abs(value - farAligned) <= SnapDistance ? farAligned : value;
}

QPoint nearestPlace(const QRect &wanted, const QList<QRect> &others)
{
    QPoint best = wanted.topLeft();
    qint64 bestDistance = std::numeric_limits<qint64>::max();
    const auto consider = [&](QPoint place) {
        const QPoint offset = place - wanted.topLeft();
        const qint64 distance = qint64(offset.x()) * offset.x() + qint64(offset.y()) * offset.y();
        if (distance < bestDistance && fits(QRect(place, wanted.size()), others)) {
            best = place;
            bestDistance = distance;
        }
    };
    for (const QRect &other : others) {
        const int left = other.x() - wanted.width();
        const int right = other.x() + other.width();
        const int above = other.y() - wanted.height();
        const int below = other.y() + other.height();
        // Beside this display at the wanted height, or flush with any display,
        // because the wanted height can be taken.
        QList<int> rows{along(wanted.y(), wanted.height(), other.y(), other.height())};
        QList<int> columns{along(wanted.x(), wanted.width(), other.x(), other.width())};
        for (const QRect &third : others) {
            rows << third.y() + third.height() << third.y() - wanted.height();
            columns << third.x() + third.width() << third.x() - wanted.width();
        }
        for (const int row : std::as_const(rows)) {
            consider({left, row});
            consider({right, row});
        }
        for (const int column : std::as_const(columns)) {
            consider({column, above});
            consider({column, below});
        }
    }
    return best;
}

void moveToOrigin(DisplayConfig &config)
{
    QRect desktop;
    for (const DisplayState &display : std::as_const(config)) {
        if (display.isPlaced()) {
            desktop = desktop.united(display.geometry());
        }
    }
    for (DisplayState &display : config) {
        if (display.isPlaced()) {
            display.position -= desktop.topLeft();
        }
    }
    // A mirror has the place of the display that it shows.
    for (DisplayState &display : config) {
        const auto source =
            std::ranges::find_if(config, [&](const DisplayState &other) { return other.id == display.mirrorOf; });
        if (display.mirrorOf != 0 && source != config.end()) {
            display.position = source->position;
        }
    }
}

} // namespace

const DisplayMode *DisplayState::mode() const
{
    const auto found = std::ranges::find_if(modes, [this](const DisplayMode &mode) { return mode.id == modeId; });
    return found == modes.end() ? nullptr : &*found;
}

QRect DisplayState::geometry() const
{
    const DisplayMode *current = mode();
    if (current == nullptr || scale <= 0) {
        return {position, QSize()};
    }
    // 2 and 8 are a quarter turn, 32 and 128 the same for a flipped picture.
    constexpr int quarterTurns = 2 | 8 | 32 | 128;
    const QSize size = (rotation & quarterTurns) != 0 ? current->size.transposed() : current->size;
    return {position, QSize(int(std::ceil(size.width() / scale)), int(std::ceil(size.height() / scale)))};
}

DisplayConfig arrangement::arranged(DisplayConfig config)
{
    QList<DisplayState *> waiting;
    for (DisplayState &display : config) {
        if (display.isPlaced()) {
            waiting.append(&display);
        }
    }
    std::ranges::stable_sort(waiting,
                             [](const DisplayState *one, const DisplayState *other) { return one->primary && !other->primary; });

    QList<QRect> done;
    while (!waiting.isEmpty()) {
        // Displays that already have a good place come first and stay there.
        auto next = std::ranges::find_if(waiting, [&](const DisplayState *one) { return fits(one->geometry(), done); });
        if (next == waiting.end()) {
            next = waiting.begin();
            (*next)->position = nearestPlace((*next)->geometry(), done);
        }
        done.append((*next)->geometry());
        waiting.erase(next);
    }
    moveToOrigin(config);
    return config;
}

DisplayConfig arrangement::moved(DisplayConfig config, int id, QPoint position)
{
    QList<QRect> others;
    DisplayState *target = nullptr;
    for (DisplayState &display : config) {
        if (display.id == id) {
            target = &display;
        } else if (display.isPlaced()) {
            others.append(display.geometry());
        }
    }
    if (target == nullptr || !target->enabled || others.isEmpty()) {
        return config;
    }
    target->mirrorOf = 0;
    target->position = position;
    target->position = nearestPlace(target->geometry(), others);
    // Displays that were only connected through the moved one follow it.
    return arranged(config);
}

DisplayConfig arrangement::resized(DisplayConfig config, int id, const QRect &before)
{
    const auto changed = std::ranges::find_if(config, [id](const DisplayState &display) { return display.id == id; });
    if (changed == config.end()) {
        return config;
    }
    const QSize growth = changed->geometry().size() - before.size();
    for (DisplayState &display : config) {
        if (display.id == id || !display.isPlaced()) {
            continue;
        }
        if (display.position.x() >= before.x() + before.width()) {
            display.position.rx() += growth.width();
        } else if (display.position.y() >= before.y() + before.height()) {
            display.position.ry() += growth.height();
        }
    }
    return arranged(config);
}
