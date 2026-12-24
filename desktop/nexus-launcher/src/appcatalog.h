#pragma once

#include "appentry.h"
#include "usagestore.h"

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

#include <optional>

class ShellSettings;

/// All installed applications and settings pages, and how often applications
/// are used. The models in this module read from it.
class AppCatalog : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// The main categories that have applications, as { id, label } objects.
    Q_PROPERTY(QVariantList categories READ categories NOTIFY applicationsChanged)

public:
    static AppCatalog *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    /// An empty catalogue. `settings` says what is pinned and may be null.
    AppCatalog(const QString &usagePath, ShellSettings *settings, QObject *parent = nullptr);

    /// Reads KDE's application database and follows its changes.
    void connectToDatabase();

    void setApplications(QList<AppEntry> applications);
    [[nodiscard]] const QList<AppEntry> &applications() const { return m_applications; }
    void setSettingsModules(const QList<SettingsModule> &modules);
    [[nodiscard]] const QList<SettingsModule> &settingsModules() const { return m_modules; }

    [[nodiscard]] QVariantList categories() const;
    [[nodiscard]] double usage(const QString &app) const { return m_usage.score(app); }
    [[nodiscard]] bool isPinned(const QString &app) const;

    /// Looks for applications that were installed since, in case no KDE
    /// service has done so. Cheap when nothing changed.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void recordLaunch(const QString &app);
    Q_INVOKABLE void clearUsage();
    /// Additional actions of a desktop file, as { id, label, icon } objects.
    Q_INVOKABLE [[nodiscard]] QVariantList actions(const QString &app) const;
    Q_INVOKABLE [[nodiscard]] QString name(const QString &app) const;

Q_SIGNALS:
    void applicationsChanged();
    void usageChanged();
    void pinnedChanged();

private:
    [[nodiscard]] const AppEntry *find(const QString &app) const;
    void load();

    UsageStore m_usage;
    ShellSettings *m_settings;
    QList<AppEntry> m_applications;
    QList<SettingsModule> m_modules;
};
