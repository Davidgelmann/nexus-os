#include "systemupdates.h"

#include <QDateTime>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace
{

constexpr qint64 Day = 86400;
/// Older package lists say nothing about today. LastChecked leaves out what
/// apt's own timer does, so this is not as short as a day.
constexpr qint64 Week = 7 * Day;

constexpr std::array Kinds{"security"_L1, "bugfix"_L1, "enhancement"_L1, "normal"_L1, "blocked"_L1};

} // namespace

SystemUpdates::SystemUpdates(QObject *parent)
    : ServiceState(parent)
{
    // Runs after QML has set every property.
    m_automaticCheckTimer.setSingleShot(true);
    m_automaticCheckTimer.setInterval(0);
    connect(&m_automaticCheckTimer, &QTimer::timeout, this, &SystemUpdates::checkAutomatically);
}

QString SystemUpdates::normalKind(const QString &kind) const
{
    if (kind == "prepare-offline"_L1) {
        return u"prepare"_s;
    }
    return kind == "check"_L1 || kind == "install"_L1 || kind == "prepare"_L1 ? kind : u"other"_s;
}

SystemUpdates::Phase SystemUpdates::phase() const
{
    if (!ready()) {
        return connecting() ? Connecting : Unavailable;
    }
    if (jobs().expecting()) {
        return jobs().expectedKind() == "check"_L1 ? Checking : Starting;
    }
    const QString kind = jobKind();
    if (!kind.isEmpty()) {
        return kind == "check"_L1     ? Checking
               : kind == "prepare"_L1 ? Downloading
               : kind == "install"_L1 ? Installing
                                      : Working;
    }
    if (!available()) {
        return Unavailable;
    }
    if (!failedAction().isEmpty()) {
        return Failed;
    }
    // A prepared update belongs to the state that the restart leaves.
    if (values().value(u"OfflinePrepared"_s).toBool() && !installBlocked()) {
        return Prepared;
    }
    if (m_count > 0) {
        return Available;
    }
    if (rebootRequired() && !installBlocked()) {
        return RestartRequired;
    }
    if (lastChecked() == 0) {
        return NotChecked;
    }
    return checkIsCurrent() ? UpToDate : Outdated;
}

bool SystemUpdates::checkIsCurrent() const
{
    const qint64 age = QDateTime::currentSecsSinceEpoch() - lastChecked();
    return !m_checkFailed && age < Week && age > -Day;
}

void SystemUpdates::jobEnded(const QString &kind, bool success)
{
    if (kind == "check"_L1) {
        m_checkFailed = !success;
    }
}

qint64 SystemUpdates::lastChecked() const
{
    return std::max<qint64>(0, values().value(u"LastChecked"_s).toLongLong());
}

bool SystemUpdates::rebootRequired() const
{
    return ready() && values().value(u"RebootRequired"_s).toBool();
}

void SystemUpdates::valuesUpdated()
{
    m_automaticCheckTimer.start();
    const QVariantList updates = values().value(u"Updates"_s).toList();
    if (updates == m_updates) {
        return;
    }
    m_updates = updates;

    std::array<QVariantList, Kinds.size()> packages;
    for (const QVariant &value : updates) {
        const QVariantMap update = value.toMap();
        const QString name = update.value(u"name"_s).toString();
        if (name.isEmpty()) {
            continue;
        }
        const auto kind = std::ranges::find(Kinds, update.value(u"kind"_s).toString());
        const qsizetype known = kind == Kinds.end() ? 3 : std::distance(Kinds.begin(), kind);
        packages.at(static_cast<std::size_t>(known))
            .append(QVariantMap{{u"name"_s, name},
                                {u"version"_s, update.value(u"version"_s).toString()},
                                {u"summary"_s, update.value(u"summary"_s).toString()}});
    }

    m_groups.clear();
    m_count = 0;
    for (std::size_t i = 0; i < Kinds.size(); ++i) {
        QVariantList &group = packages.at(i);
        if (group.isEmpty()) {
            continue;
        }
        std::ranges::sort(group, {},
                          [](const QVariant &package) { return package.toMap().value(u"name"_s).toString(); });
        if (Kinds.at(i) != "blocked"_L1) {
            m_count += static_cast<int>(group.size());
        }
        m_groups.append(QVariantMap{{u"kind"_s, QString(Kinds.at(i))}, {u"packages"_s, group}});
    }
    m_securityCount = static_cast<int>(packages.front().size());
    Q_EMIT updatesChanged();
}

void SystemUpdates::setRecoveryReady(bool ready)
{
    m_recoveryReady = ready;
    Q_EMIT changed();
}

void SystemUpdates::setRecoveryValues(const QVariantMap &values)
{
    m_recoveryValues = values;
    Q_EMIT changed();
}

bool SystemUpdates::recoverySupported() const
{
    return m_recoveryReady && m_recoveryValues.value(u"Supported"_s).toBool();
}

bool SystemUpdates::restorePending() const
{
    return m_recoveryReady && !m_recoveryValues.value(u"PendingRestore"_s).toString().isEmpty();
}

QString SystemUpdates::bootedSnapshot() const
{
    // Older versions of the service do not have the property.
    return m_recoveryReady ? m_recoveryValues.value(u"BootedSnapshot"_s).toString() : QString();
}

qint64 SystemUpdates::bootedSnapshotTime() const
{
    const QString id = bootedSnapshot();
    const QVariantList snapshots = m_recoveryValues.value(u"Snapshots"_s).toList();
    const auto booted = std::ranges::find_if(
        snapshots, [&](const QVariant &snapshot) { return snapshot.toMap().value(u"id"_s).toString() == id; });
    return id.isEmpty() || booted == snapshots.end() ? 0 : booted->toMap().value(u"created"_s).toLongLong();
}

qint64 SystemUpdates::newestSnapshot() const
{
    qint64 newest = 0;
    const QVariantList snapshots = m_recoveryValues.value(u"Snapshots"_s).toList();
    for (const QVariant &snapshot : snapshots) {
        newest = std::max(newest, snapshot.toMap().value(u"created"_s).toLongLong());
    }
    return recoverySupported() ? newest : 0;
}

void SystemUpdates::setAutomaticCheck(bool enabled)
{
    m_automaticCheck = enabled;
    Q_EMIT changed();
}

void SystemUpdates::check()
{
    if (busy() || !available()) {
        return;
    }
    startJob(u"check"_s, u"Check"_s);
    Q_EMIT checkStarted();
}

void SystemUpdates::install(const QString &kind)
{
    // No snapshot is requested here: the Recovery service makes one each time
    // before packages change.
    if (!busy() && available() && !installBlocked() && m_count > 0) {
        startJob(kind, kind == "prepare"_L1 ? u"PrepareOffline"_s : u"Install"_s);
    }
}

void SystemUpdates::retry()
{
    const QString action = failedAction();
    if (action != "check"_L1 && m_count > 0) {
        install(action);
    } else {
        // Without a list, half of the work may be done, so look first.
        check();
    }
}

void SystemUpdates::cancelOffline()
{
    dismiss();
    call(u"CancelOffline"_s, {}, [this](const QVariant &, const QString &errorName, const QString &) {
        if (!errorName.isEmpty()) {
            setProblem(u"cancel-offline"_s);
        }
    });
}

void SystemUpdates::checkAutomatically()
{
    if (m_automaticCheckDone || !available()) {
        return;
    }
    // Only the first look counts, so turning the option on later or a service
    // that returns does not start a check.
    m_automaticCheckDone = true;
    const qint64 age = QDateTime::currentSecsSinceEpoch() - lastChecked();
    // New package lists can make PackageKit drop a prepared update.
    const bool prepared = values().value(u"OfflinePrepared"_s).toBool();
    if (m_automaticCheck && !busy() && !prepared && (age > Day || age < -Day)) {
        check();
    }
}
