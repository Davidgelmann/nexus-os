#include "firstrun.h"

#include <QLoggingCategory>
#include <QSettings>

#include <cstring>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcFirstRun, "nexus.welcome.firstrun")

namespace
{

QString finishedKey()
{
    return u"finished"_s;
}

QString showAtLoginKey()
{
    return u"showAtLogin"_s;
}

// QVariant::toBool() would read any unknown text as true.
bool isTrue(const QSettings &settings, const QString &key)
{
    const QString text = settings.value(key).toString();
    return text == "true"_L1 || text == "1"_L1;
}

} // namespace

FirstRun::FirstRun()
    : FirstRun(QSettings(u"nexus-os"_s, u"NexusWelcome"_s).fileName())
{
}

FirstRun::FirstRun(QString path)
    : m_path(std::move(path))
{
}

bool FirstRun::shouldOpen() const
{
    const QSettings settings(m_path, QSettings::IniFormat);
    if (settings.contains(showAtLoginKey())) {
        return isTrue(settings, showAtLoginKey());
    }
    return !isTrue(settings, finishedKey());
}

bool FirstRun::showAtLogin() const
{
    return isTrue(QSettings(m_path, QSettings::IniFormat), showAtLoginKey());
}

bool FirstRun::setShowAtLogin(bool show) const
{
    return store(showAtLoginKey(), show);
}

bool FirstRun::setFinished() const
{
    return store(finishedKey(), true);
}

bool FirstRun::store(const QString &key, bool value) const
{
    QSettings settings(m_path, QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(lcFirstRun) << "Cannot save" << key << "to" << m_path;
        return false;
    }
    return true;
}

bool FirstRun::takeOption(int &argc, char *argv[])
{
    int kept = 0;
    for (int i = 0; i < argc; ++i) {
        if (i == 0 || std::strcmp(argv[i], "--first-run") != 0) {
            argv[kept++] = argv[i];
        }
    }
    const bool found = kept < argc;
    argc = kept;
    argv[argc] = nullptr;
    return found;
}
