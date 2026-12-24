#pragma once

#include "displaybackend.h"

#include <KScreen/Types>

/// Displays through libkscreen, which talks to KWin.
class KScreenBackend : public DisplayBackend
{
    Q_OBJECT

public:
    explicit KScreenBackend(QObject *parent = nullptr);

    void load() override;
    void apply(const DisplayConfig &config) override;

private:
    void watch(const KScreen::ConfigPtr &config);

    KScreen::ConfigPtr m_watched;
};
