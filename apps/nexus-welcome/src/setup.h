#pragma once

#include "appearancefile.h"
#include "firstrun.h"

#include <QObject>
#include <QQmlEngine>

/// What the pages of Welcome can read and change on this computer.
class Setup : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool liveSession READ liveSession CONSTANT)
    Q_PROPERTY(bool showAtLogin READ showAtLogin NOTIFY showAtLoginChanged)
    /// `nexus-settings` is installed.
    Q_PROPERTY(bool networkSettingsAvailable READ networkSettingsAvailable CONSTANT)

public:
    explicit Setup(QObject *parent = nullptr);

    [[nodiscard]] bool liveSession() const { return m_liveSession; }
    [[nodiscard]] bool showAtLogin() const { return m_firstRun.showAtLogin(); }
    [[nodiscard]] bool networkSettingsAvailable() const { return !m_settingsProgram.isEmpty(); }

    // These return false when the change could not be saved.
    Q_INVOKABLE bool setShowAtLogin(bool show);
    Q_INVOKABLE bool setFinished();
    /// `mode` is a value of Theme.Mode.
    Q_INVOKABLE bool setColorMode(int mode);
    Q_INVOKABLE bool setReducedMotion(bool reduced);
    Q_INVOKABLE bool setReducedTransparency(bool reduced);

    /// An application with this desktop file ID exists.
    Q_INVOKABLE [[nodiscard]] bool installed(const QString &desktopId) const;
    /// Returns false when the program could not be started.
    Q_INVOKABLE bool openNetworkSettings();

Q_SIGNALS:
    void showAtLoginChanged();

private:
    AppearanceFile m_appearance;
    FirstRun m_firstRun;
    QString m_settingsProgram;
    bool m_liveSession;
};
