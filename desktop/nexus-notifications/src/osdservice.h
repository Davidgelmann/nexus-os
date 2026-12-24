#pragma once

#include <QDBusServiceWatcher>
#include <QMap>
#include <QObject>
#include <QQmlEngine>
#include <QRect>

/// Receives level and state changes from KDE's daemons for the on-screen
/// display. They call `org.kde.osdService` on `/org/kde/osdService` of the bus
/// name `org.kde.plasmashell`, so this process takes that name while no
/// plasmashell has it.
class OsdService : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Osd)
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "org.kde.osdService")

    /// Name of a Glyph, or empty if only `iconName` fits.
    Q_PROPERTY(QString glyph READ glyph NOTIFY changed)
    Q_PROPERTY(QString iconName READ iconName NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    /// True if there is a level to show, from 0 to `maximum` percent.
    Q_PROPERTY(bool hasLevel READ hasLevel NOTIFY changed)
    Q_PROPERTY(int level READ level NOTIFY changed)
    Q_PROPERTY(int maximum READ maximum NOTIFY changed)

public:
    explicit OsdService(QObject *parent = nullptr);

    [[nodiscard]] QString glyph() const { return m_state.glyph; }
    [[nodiscard]] QString iconName() const { return m_state.iconName; }
    [[nodiscard]] QString text() const { return m_state.text; }
    [[nodiscard]] bool hasLevel() const { return m_state.level >= 0; }
    [[nodiscard]] int level() const { return m_state.level; }
    [[nodiscard]] int maximum() const { return m_state.maximum; }

    /// Makes the service reachable. Tests use the class without it.
    Q_INVOKABLE void registerOnBus();

public Q_SLOTS:
    // KDE's interface. Names and arguments are fixed.
    Q_SCRIPTABLE void brightnessChanged(int percent);
    Q_SCRIPTABLE void screenBrightnessChanged(int percent, const QString &displayId, const QString &displayLabel,
                                              int priority, const QRect &screenRect);
    Q_SCRIPTABLE void keyboardBrightnessChanged(int percent);
    Q_SCRIPTABLE void volumeChanged(int percent);
    Q_SCRIPTABLE void volumeChanged(int percent, int maximumPercent);
    Q_SCRIPTABLE void microphoneVolumeChanged(int percent);
    Q_SCRIPTABLE void mediaPlayerVolumeChanged(int percent, const QString &playerName, const QString &playerIconName);
    Q_SCRIPTABLE void kbdLayoutChanged(const QString &layoutName);
    Q_SCRIPTABLE void virtualDesktopChanged(const QString &currentVirtualDesktopName);
    Q_SCRIPTABLE void touchpadEnabledChanged(bool touchpadEnabled);
    Q_SCRIPTABLE void wifiEnabledChanged(bool wifiEnabled);
    Q_SCRIPTABLE void bluetoothEnabledChanged(bool bluetoothEnabled);
    Q_SCRIPTABLE void wwanEnabledChanged(bool wwanEnabled);
    Q_SCRIPTABLE void virtualKeyboardEnabledChanged(bool virtualKeyboardEnabled);
    Q_SCRIPTABLE void powerManagementInhibitedChanged(bool inhibited);
    Q_SCRIPTABLE void powerProfileChanged(const QString &profile);
    Q_SCRIPTABLE void showText(const QString &icon, const QString &text);

Q_SIGNALS:
    void changed();
    /// Emitted for every call, also if the values stay the same.
    void shown();

private:
    struct State {
        QString glyph;
        QString iconName;
        QString text;
        int level = -1;
        int maximum = 100;
    };
    void show(const State &state);
    void claimName();

    State m_state;
    QMap<QString, int> m_screenLevels;
    QDBusServiceWatcher m_watcher;
};
