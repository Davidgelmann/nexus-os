#include "updateoptions.h"

#include <QLoggingCategory>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{

Q_LOGGING_CATEGORY(log, "nexus.updatecenter.options")

constexpr auto AutomaticCheck = "AutomaticCheck"_L1;
constexpr auto SnapshotFirst = "SnapshotFirst"_L1;
constexpr auto SeenFailure = "SeenFailure"_L1;

} // namespace

UpdateOptions::UpdateOptions(QObject *parent)
    : QObject(parent)
    , m_path(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
             "/nexus-os/update-center.conf"_L1)
{
    const QSettings settings(m_path, QSettings::IniFormat);
    m_automaticCheck = settings.value(AutomaticCheck, true).toBool();
    m_snapshotFirst = settings.value(SnapshotFirst, true).toBool();
    m_seenFailure = settings.value(SeenFailure, 0).toLongLong();
}

void UpdateOptions::store(const QString &key, const QVariant &value)
{
    QSettings settings(m_path, QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(log) << "Could not write" << m_path;
    }
    Q_EMIT changed();
}

void UpdateOptions::setAutomaticCheck(bool enabled)
{
    if (m_automaticCheck != enabled) {
        m_automaticCheck = enabled;
        store(AutomaticCheck, enabled);
    }
}

void UpdateOptions::setSnapshotFirst(bool enabled)
{
    if (m_snapshotFirst != enabled) {
        m_snapshotFirst = enabled;
        store(SnapshotFirst, enabled);
    }
}

void UpdateOptions::setSeenFailure(qint64 time)
{
    if (m_seenFailure != time) {
        m_seenFailure = time;
        store(SeenFailure, time);
    }
}
