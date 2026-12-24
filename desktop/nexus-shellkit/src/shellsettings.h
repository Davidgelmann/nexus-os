#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QUrl>

/// Per-user settings that all shell components share. Each component is its
/// own process, so changes made by another one are picked up from the files:
///
/// - `$XDG_CONFIG_HOME/nexus-os/nexus-shell.conf` holds the appearance. The
///   settings window writes it, this class only reads it.
/// - `$XDG_CONFIG_HOME/nexus-os/desktop.conf` holds the dock, background and
///   notification settings.
///
/// Values read from disk are validated.
class ShellSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// 0 follows the system, 1 is light, 2 is dark. Same order as Theme.Mode.
    Q_PROPERTY(int colorMode READ colorMode NOTIFY appearanceChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion NOTIFY appearanceChanged)
    Q_PROPERTY(bool reducedTransparency READ reducedTransparency NOTIFY appearanceChanged)

    /// Desktop file IDs without ".desktop", in dock order.
    Q_PROPERTY(QStringList pinnedApps READ pinnedApps WRITE setPinnedApps NOTIFY pinnedAppsChanged)
    Q_PROPERTY(bool dockAutoHide READ dockAutoHide WRITE setDockAutoHide NOTIFY dockAutoHideChanged)
    Q_PROPERTY(int dockIconSize READ dockIconSize WRITE setDockIconSize NOTIFY dockIconSizeChanged)
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY doNotDisturbChanged)
    /// The user's own desktop picture, a readable file on this computer. Empty
    /// shows the NEXUS wallpaper. Anything else is rejected.
    Q_PROPERTY(QUrl backgroundPicture READ backgroundPicture WRITE setBackgroundPicture NOTIFY backgroundPictureChanged)

public:
    static constexpr int MinimumIconSize = 32;
    static constexpr int MaximumIconSize = 96;

    explicit ShellSettings(QObject *parent = nullptr);
    /// Reads and writes in `directory` instead of the user's folder.
    explicit ShellSettings(const QString &directory, QObject *parent = nullptr);

    [[nodiscard]] int colorMode() const { return m_values.colorMode; }
    [[nodiscard]] bool reducedMotion() const { return m_values.reducedMotion; }
    [[nodiscard]] bool reducedTransparency() const { return m_values.reducedTransparency; }
    [[nodiscard]] QStringList pinnedApps() const { return m_values.pinnedApps; }
    [[nodiscard]] bool dockAutoHide() const { return m_values.dockAutoHide; }
    [[nodiscard]] int dockIconSize() const { return m_values.dockIconSize; }
    [[nodiscard]] bool doNotDisturb() const { return m_values.doNotDisturb; }
    [[nodiscard]] QUrl backgroundPicture() const { return m_values.backgroundPicture; }

    void setPinnedApps(const QStringList &apps);
    void setDockAutoHide(bool autoHide);
    void setDockIconSize(int size);
    void setDoNotDisturb(bool enabled);
    void setBackgroundPicture(const QUrl &picture);

    Q_INVOKABLE [[nodiscard]] bool isPinned(const QString &app) const { return m_values.pinnedApps.contains(app); }
    Q_INVOKABLE void setPinned(const QString &app, bool pinned);

Q_SIGNALS:
    void appearanceChanged();
    void pinnedAppsChanged();
    void dockAutoHideChanged();
    void dockIconSizeChanged();
    void doNotDisturbChanged();
    void backgroundPictureChanged();

private:
    struct Values {
        int colorMode = 0;
        bool reducedMotion = false;
        bool reducedTransparency = false;
        QStringList pinnedApps;
        bool dockAutoHide = false;
        int dockIconSize = 48;
        bool doNotDisturb = false;
        QUrl backgroundPicture;
    };

    [[nodiscard]] Values read() const;
    void reload();
    void apply(const Values &values);
    void store(const QString &key, const QVariant &value);
    void watchFiles();

    QString m_directory;
    Values m_values;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
};
