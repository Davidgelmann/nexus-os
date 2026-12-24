#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QSettings>

/// Per-user appearance preferences, stored with QSettings under
/// $XDG_CONFIG_HOME. Values read from disk are validated.
class AppearanceSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(ColorMode colorMode READ colorMode WRITE setColorMode NOTIFY colorModeChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY reducedMotionChanged)
    Q_PROPERTY(bool reducedTransparency READ reducedTransparency WRITE setReducedTransparency NOTIFY
                   reducedTransparencyChanged)

public:
    /// Order matches Theme.Mode in Nexus.UI; a test checks that.
    enum class ColorMode {
        System,
        Light,
        Dark
    };
    Q_ENUM(ColorMode)

    explicit AppearanceSettings(QObject *parent = nullptr);

    [[nodiscard]] ColorMode colorMode() const { return m_colorMode; }
    void setColorMode(ColorMode mode);

    [[nodiscard]] bool reducedMotion() const { return m_reducedMotion; }
    void setReducedMotion(bool reduced);

    [[nodiscard]] bool reducedTransparency() const { return m_reducedTransparency; }
    void setReducedTransparency(bool reduced);

Q_SIGNALS:
    void colorModeChanged();
    void reducedMotionChanged();
    void reducedTransparencyChanged();

private:
    [[nodiscard]] bool storedFlag(const QString &key) const;
    void store(const QString &key, const QVariant &value);

    QSettings m_settings;
    ColorMode m_colorMode = ColorMode::System;
    bool m_reducedMotion = false;
    bool m_reducedTransparency = false;
};
