#include "shellsettings.h"

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <chrono>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSettings, "nexus.shellkit.settings")

namespace
{

QString pinnedAppsKey()
{
    return QStringLiteral("dock/pinnedApps");
}

QString autoHideKey()
{
    return QStringLiteral("dock/autoHide");
}

QString iconSizeKey()
{
    return QStringLiteral("dock/iconSize");
}

QString doNotDisturbKey()
{
    return QStringLiteral("notifications/doNotDisturb");
}

QString backgroundPictureKey()
{
    return QStringLiteral("background/picture");
}

// QVariant::toBool() would read any unknown text as true.
bool readBool(const QSettings &settings, const QString &key, bool fallback)
{
    const QString text = settings.value(key, fallback).toString();
    if (text == "true"_L1 || text == "1"_L1) {
        return true;
    }
    if (text == "false"_L1 || text == "0"_L1) {
        return false;
    }
    qCWarning(lcSettings) << "Ignoring" << key << "with unknown value" << text;
    return fallback;
}

int readColorMode(const QSettings &settings)
{
    const QString name = settings.value(QStringLiteral("appearance/colorMode"), QStringLiteral("System")).toString();
    const int mode = int(QStringList{u"System"_s, u"Light"_s, u"Dark"_s}.indexOf(name));
    if (mode < 0) {
        qCWarning(lcSettings) << "Ignoring unknown colour mode" << name;
        return 0;
    }
    return mode;
}

QStringList validApps(const QStringList &apps)
{
    QStringList result;
    for (const QString &app : apps) {
        if (!app.isEmpty() && !app.contains(u'/') && !result.contains(app)) {
            result.append(app);
        }
    }
    return result;
}

bool isReadablePicture(const QString &path)
{
    const QFileInfo file(path);
    return file.isAbsolute() && file.isFile() && file.isReadable();
}

QUrl readPicture(const QSettings &settings)
{
    const QString path = settings.value(backgroundPictureKey()).toString();
    if (path.isEmpty()) {
        return {};
    }
    if (!isReadablePicture(path)) {
        qCWarning(lcSettings) << "Ignoring a background picture that is not a readable file:" << path;
        return {};
    }
    return QUrl::fromLocalFile(path);
}

/// The NEXUS application if it is installed, otherwise its KDE counterpart.
QString firstInstalled(const QString &nexusApp, const QString &kdeApp)
{
    const QString id = u"io.github.davidgelmann."_s + nexusApp;
    const bool found = !QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + u".desktop"_s).isEmpty();
    return found ? id : kdeApp;
}

QStringList defaultPinnedApps()
{
    return {firstInstalled(u"NexusFiles"_s, u"org.kde.dolphin"_s), u"firefox_firefox"_s,
            firstInstalled(u"NexusTerminal"_s, u"org.kde.konsole"_s),
            firstInstalled(u"NexusStore"_s, u"org.kde.discover"_s),
            firstInstalled(u"NexusSettings"_s, u"systemsettings"_s)};
}

} // namespace

ShellSettings::ShellSettings(QObject *parent)
    : ShellSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/nexus-os"_L1, parent)
{
}

ShellSettings::ShellSettings(const QString &directory, QObject *parent)
    : QObject(parent)
    , m_directory(directory)
{
    // The folder must exist to notice a file that another process creates.
    if (!QDir().mkpath(m_directory)) {
        qCWarning(lcSettings) << "Cannot create" << m_directory;
    }
    m_values = read();
    watchFiles();

    // One save causes several events, and QSettings replaces the file.
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(std::chrono::milliseconds(50));
    connect(&m_reloadTimer, &QTimer::timeout, this, &ShellSettings::reload);
    const auto schedule = [this] { m_reloadTimer.start(); };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, schedule);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, schedule);
}

void ShellSettings::watchFiles()
{
    for (const QString &path : {m_directory, m_directory + "/nexus-shell.conf"_L1, m_directory + "/desktop.conf"_L1}) {
        if (QFileInfo::exists(path) && !m_watcher.files().contains(path) && !m_watcher.directories().contains(path)) {
            m_watcher.addPath(path);
        }
    }
}

ShellSettings::Values ShellSettings::read() const
{
    const QSettings appearance(m_directory + "/nexus-shell.conf"_L1, QSettings::IniFormat);
    const QSettings desktop(m_directory + "/desktop.conf"_L1, QSettings::IniFormat);

    Values values;
    values.colorMode = readColorMode(appearance);
    values.reducedMotion = readBool(appearance, u"appearance/reducedMotion"_s, false);
    values.reducedTransparency = readBool(appearance, u"appearance/reducedTransparency"_s, false);
    values.pinnedApps = validApps(desktop.value(pinnedAppsKey(), defaultPinnedApps()).toStringList());
    values.dockAutoHide = readBool(desktop, autoHideKey(), false);
    bool ok = false;
    const int iconSize = desktop.value(iconSizeKey(), values.dockIconSize).toInt(&ok);
    if (ok) {
        values.dockIconSize = std::clamp(iconSize, MinimumIconSize, MaximumIconSize);
    } else {
        qCWarning(lcSettings) << "Ignoring a dock icon size that is not a number";
    }
    values.doNotDisturb = readBool(desktop, doNotDisturbKey(), false);
    values.backgroundPicture = readPicture(desktop);
    return values;
}

void ShellSettings::reload()
{
    watchFiles();
    apply(read());
}

void ShellSettings::apply(const Values &values)
{
    const Values old = std::exchange(m_values, values);
    if (old.colorMode != values.colorMode || old.reducedMotion != values.reducedMotion ||
        old.reducedTransparency != values.reducedTransparency) {
        Q_EMIT appearanceChanged();
    }
    if (old.pinnedApps != values.pinnedApps) {
        Q_EMIT pinnedAppsChanged();
    }
    if (old.dockAutoHide != values.dockAutoHide) {
        Q_EMIT dockAutoHideChanged();
    }
    if (old.dockIconSize != values.dockIconSize) {
        Q_EMIT dockIconSizeChanged();
    }
    if (old.doNotDisturb != values.doNotDisturb) {
        Q_EMIT doNotDisturbChanged();
    }
    if (old.backgroundPicture != values.backgroundPicture) {
        Q_EMIT backgroundPictureChanged();
    }
}

void ShellSettings::setPinnedApps(const QStringList &apps)
{
    const QStringList valid = validApps(apps);
    if (m_values.pinnedApps == valid) {
        return;
    }
    m_values.pinnedApps = valid;
    store(pinnedAppsKey(), valid);
    Q_EMIT pinnedAppsChanged();
}

void ShellSettings::setPinned(const QString &app, bool pinned)
{
    QStringList apps = m_values.pinnedApps;
    if (pinned && !apps.contains(app)) {
        apps.append(app);
    } else if (!pinned) {
        apps.removeAll(app);
    }
    setPinnedApps(apps);
}

void ShellSettings::setDockAutoHide(bool autoHide)
{
    if (m_values.dockAutoHide == autoHide) {
        return;
    }
    m_values.dockAutoHide = autoHide;
    store(autoHideKey(), autoHide);
    Q_EMIT dockAutoHideChanged();
}

void ShellSettings::setDockIconSize(int size)
{
    const int valid = std::clamp(size, MinimumIconSize, MaximumIconSize);
    if (m_values.dockIconSize == valid) {
        return;
    }
    m_values.dockIconSize = valid;
    store(iconSizeKey(), valid);
    Q_EMIT dockIconSizeChanged();
}

void ShellSettings::setDoNotDisturb(bool enabled)
{
    if (m_values.doNotDisturb == enabled) {
        return;
    }
    m_values.doNotDisturb = enabled;
    store(doNotDisturbKey(), enabled);
    Q_EMIT doNotDisturbChanged();
}

void ShellSettings::setBackgroundPicture(const QUrl &picture)
{
    const QString path = picture.toLocalFile();
    if (!picture.isEmpty() && !isReadablePicture(path)) {
        qCWarning(lcSettings) << "Rejecting a background picture that is not a readable file:" << picture;
        return;
    }
    const QUrl valid = path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
    if (m_values.backgroundPicture == valid) {
        return;
    }
    m_values.backgroundPicture = valid;
    store(backgroundPictureKey(), path);
    Q_EMIT backgroundPictureChanged();
}

void ShellSettings::store(const QString &key, const QVariant &value)
{
    QSettings settings(m_directory + "/desktop.conf"_L1, QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(lcSettings) << "Cannot save" << key << "to" << settings.fileName();
    }
}
