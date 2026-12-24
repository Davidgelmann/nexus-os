#include "appcatalog.h"

#include "shellsettings.h"

#include <KApplicationTrader>
#include <KPluginMetaData>
#include <KService>
#include <KServiceAction>
#include <KSycoca>

#include <QCollator>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcCatalog, "nexus.launcher.catalog")

namespace
{

QString idOf(const KService &service)
{
    // Without a menu file name, KService gives the full path instead.
    QString id = service.menuId().isEmpty() ? QFileInfo(service.entryPath()).fileName() : service.menuId();
    if (id.endsWith(".desktop"_L1)) {
        id.chop(int(".desktop"_L1.size()));
    }
    return id;
}

bool isInstalled(const KService &service)
{
    const auto program = service.property<QString>(u"TryExec"_s);
    return program.isEmpty() || !QStandardPaths::findExecutable(program).isEmpty();
}

QList<AppEntry> readApplications()
{
    const KService::List services = KApplicationTrader::query([](const KService::Ptr &service) {
        return service->isApplication() && !service->noDisplay() && service->showInCurrentDesktop() &&
               service->showOnCurrentPlatform() && !service->name().isEmpty() && isInstalled(*service);
    });
    QList<AppEntry> applications;
    QSet<QString> seen;
    for (const KService::Ptr &service : services) {
        AppEntry entry{.id = idOf(*service),
                       .name = service->name().simplified(),
                       .genericName = service->genericName().simplified(),
                       .comment = service->comment().simplified(),
                       .icon = service->icon(),
                       .keywords = service->keywords(),
                       .categories = service->categories(),
                       .actions = {},
                       .mainCategory = {},
                       .terms = {}};
        if (seen.contains(entry.id)) {
            continue;
        }
        seen.insert(entry.id);
        const QList<KServiceAction> actions = service->actions();
        for (const KServiceAction &action : actions) {
            if (!action.noDisplay() && !action.isSeparator()) {
                entry.actions.append({.id = action.name(), .label = action.text().simplified(), .icon = action.icon()});
            }
        }
        entry.prepare();
        applications.append(std::move(entry));
    }
    return applications;
}

QList<SettingsModule> readSettingsModules()
{
    QList<SettingsModule> modules;
    if (!KService::serviceByStorageId(u"systemsettings"_s)) {
        return modules;
    }
    for (const QString &folder : {u"plasma/kcms/systemsettings"_s, u"plasma/kcms/systemsettings_qwidgets"_s}) {
        const QList<KPluginMetaData> plugins = KPluginMetaData::findPlugins(folder);
        for (const KPluginMetaData &plugin : plugins) {
            if (plugin.isHidden() || plugin.name().isEmpty()) {
                continue;
            }
            const QStringList platforms = plugin.value(u"X-KDE-OnlyShowOnQtPlatforms"_s, QStringList());
            if (!platforms.isEmpty() && !platforms.contains(u"wayland"_s)) {
                continue;
            }
            const QStringList keywords = plugin.value(u"X-KDE-Keywords"_s).split(u',', Qt::SkipEmptyParts);
            modules.append({.id = plugin.pluginId(),
                            .name = plugin.name().simplified(),
                            .comment = plugin.description().simplified(),
                            .icon = plugin.iconName(),
                            .terms = nexus::SearchTerms::from(plugin.name(), keywords)});
        }
    }
    return modules;
}

} // namespace

AppCatalog *AppCatalog::create(QQmlEngine *qmlEngine, QJSEngine * /*jsEngine*/)
{
    auto *settings = qmlEngine->singletonInstance<ShellSettings *>("Nexus.ShellKit", "ShellSettings");
    auto *catalog = new AppCatalog(UsageStore::defaultPath(), settings);
    catalog->connectToDatabase();
    return catalog;
}

AppCatalog::AppCatalog(const QString &usagePath, ShellSettings *settings, QObject *parent)
    : QObject(parent)
    , m_usage(usagePath)
    , m_settings(settings)
{
    if (m_settings != nullptr) {
        connect(m_settings, &ShellSettings::pinnedAppsChanged, this, &AppCatalog::pinnedChanged);
    }
}

void AppCatalog::connectToDatabase()
{
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, &AppCatalog::load);
    load();
}

void AppCatalog::load()
{
    setSettingsModules(readSettingsModules());
    setApplications(readApplications());
    qCDebug(lcCatalog) << m_applications.size() << "applications," << m_modules.size() << "settings pages";
}

void AppCatalog::refresh()
{
    KSycoca::self()->ensureCacheValid();
}

void AppCatalog::setApplications(QList<AppEntry> applications)
{
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::sort(applications.begin(), applications.end(), [&collator](const AppEntry &left, const AppEntry &right) {
        const int order = collator.compare(left.name, right.name);
        return order != 0 ? order < 0 : left.id < right.id;
    });
    const auto same = [](const AppEntry &left, const AppEntry &right) { return left.sameAs(right); };
    if (std::equal(applications.cbegin(), applications.cend(), m_applications.cbegin(), m_applications.cend(), same)) {
        return;
    }
    m_applications = std::move(applications);
    Q_EMIT applicationsChanged();
}

void AppCatalog::setSettingsModules(const QList<SettingsModule> &modules)
{
    m_modules = modules;
}

QVariantList AppCatalog::categories() const
{
    QSet<QString> used;
    for (const AppEntry &app : m_applications) {
        used.insert(app.mainCategory);
    }
    QVariantList result;
    const QList<AppCategory> categories = mainCategories();
    for (const AppCategory &category : categories) {
        if (used.contains(category.id)) {
            result.append(QVariantMap{{u"id"_s, category.id}, {u"label"_s, category.label}});
        }
    }
    return result;
}

bool AppCatalog::isPinned(const QString &app) const
{
    return m_settings != nullptr && m_settings->isPinned(app);
}

void AppCatalog::recordLaunch(const QString &app)
{
    m_usage.record(app);
    Q_EMIT usageChanged();
}

void AppCatalog::clearUsage()
{
    m_usage.clear();
    Q_EMIT usageChanged();
}

const AppEntry *AppCatalog::find(const QString &app) const
{
    const auto entry = std::find_if(m_applications.cbegin(), m_applications.cend(),
                                    [&app](const AppEntry &candidate) { return candidate.id == app; });
    return entry == m_applications.cend() ? nullptr : &*entry;
}

QVariantList AppCatalog::actions(const QString &app) const
{
    QVariantList result;
    if (const AppEntry *entry = find(app)) {
        for (const AppAction &action : entry->actions) {
            result.append(QVariantMap{{u"id"_s, action.id}, {u"label"_s, action.label}, {u"icon"_s, action.icon}});
        }
    }
    return result;
}

QString AppCatalog::name(const QString &app) const
{
    const AppEntry *entry = find(app);
    return entry != nullptr ? entry->name : app;
}
