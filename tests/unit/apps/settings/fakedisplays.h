#pragma once

#include "displaybackend.h"

#include <algorithm>

/// Displays without a compositor. Answers like KScreenBackend, but at once.
class FakeDisplays : public DisplayBackend
{
    Q_OBJECT

public:
    explicit FakeDisplays(DisplayConfig initial)
        : config(std::move(initial))
    {
    }

    void load() override
    {
        if (config.isEmpty()) {
            Q_EMIT unavailable(QStringLiteral("no backend"));
        } else {
            Q_EMIT loaded(config);
        }
    }

    void apply(const DisplayConfig &wanted) override
    {
        applications.append(wanted);
        if (silent) {
            return;
        }
        if (failures > 0) {
            --failures;
            Q_EMIT applied(QStringLiteral("busy"));
            return;
        }
        for (const DisplayState &display : wanted) {
            if (std::ranges::find(config, display.id, &DisplayState::id) == config.end()) {
                Q_EMIT applied(QStringLiteral("disconnected"));
                return;
            }
        }
        if (error.isEmpty()) {
            config = wanted;
        }
        Q_EMIT applied(error);
    }

    DisplayConfig config;
    QList<DisplayConfig> applications;
    QString error;
    /// How many changes fail before one works.
    int failures = 0;
    /// Never answers a change.
    bool silent = false;

    /// Two displays side by side, the left one is the primary one.
    static DisplayConfig two()
    {
        const QList<DisplayMode> modes{{.id = QStringLiteral("1"), .size = {1920, 1080}, .refreshRate = 60},
                                       {.id = QStringLiteral("2"), .size = {1920, 1080}, .refreshRate = 144},
                                       {.id = QStringLiteral("3"), .size = {1280, 720}, .refreshRate = 60},
                                       {.id = QStringLiteral("4"), .size = {1280, 720}, .refreshRate = 120}};
        DisplayState left;
        left.id = 1;
        left.name = QStringLiteral("eDP-1");
        left.description = QStringLiteral("Built-in display");
        left.enabled = true;
        left.primary = true;
        left.modeId = QStringLiteral("1");
        left.modes = modes;
        DisplayState right = left;
        right.id = 2;
        right.name = QStringLiteral("DP-1");
        right.description = QStringLiteral("Example 27");
        right.primary = false;
        right.position = {1920, 0};
        right.modeId = QStringLiteral("2");
        return {left, right};
    }
};
