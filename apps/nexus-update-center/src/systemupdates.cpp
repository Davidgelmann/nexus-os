#include "systemupdates.h"

#include <QDateTime>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace
{

constexpr qint64 Day = 86400;
/// The service may create snapshots of the kind "update" itself, and a second
/// attempt should not make another one.
constexpr qint64 RecentSnapshot = 600;

constexpr std::array Kinds{"security"_L1, "bugfix"_L1, "enhancement"_L1, "normal"_L1, "blocked"_L1};

} // namespace

SystemUpdates::SystemUpdates(QObject *parent)
    : ServiceState(u"Updates"_s, parent)
{
    // Runs after QML has set every property.
    m_automaticCheckTimer.setSingleShot(true);
    m_automaticCheckTimer.setInterval(0);
    connect(&m_automaticCheckTimer, &QTimer::timeout, this, &SystemUpdates::checkAutomatically);
}

QString SystemUpdates::normalKind(const QString &kind) const
{
    // The contract does not list the kinds, so this goes by words.
    const QString name = kind.toLower();
    const auto has = [&](QLatin1StringView word) { return name.contains(word); };
    if (has("check"_L1) || has("refresh"_L1)) {
        return u"check"_s;
    }
    if (has("prepare"_L1) || has("offline"_L1) || has("download"_L1)) {
        return u"prepare"_s;
    }
    if (has("install"_L1) || has("update"_L1)) {
        return u"install"_s;
    }
    return u"other"_s;
}

SystemUpdates::Phase SystemUpdates::phase() const
{
    if (!ready()) {
        return connecting() ? Connecting : Unavailable;
    }
    if (m_creatingSnapshot) {
        return Snapshot;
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
    if (values().value(u"OfflinePrepared"_s).toBool()) {
        return Prepared;
    }
    if (m_count > 0) {
        return Available;
    }
    if (rebootRequired()) {
        return RestartRequired;
    }
    return lastChecked() > 0 ? UpToDate : NotChecked;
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

qint64 SystemUpdates::newestSnapshot() const
{
    qint64 newest = 0;
    const QVariantList snapshots = m_recoveryValues.value(u"Snapshots"_s).toList();
    for (const QVariant &snapshot : snapshots) {
        newest = std::max(newest, snapshot.toMap().value(u"created"_s).toLongLong());
    }
    return recoverySupported() ? newest : 0;
}

void SystemUpdates::setSnapshotFirst(bool enabled)
{
    m_snapshotFirst = enabled;
    Q_EMIT changed();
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

bool SystemUpdates::needsSnapshot() const
{
    if (!m_snapshotFirst || !recoverySupported()) {
        return false;
    }
    const qint64 age = QDateTime::currentSecsSinceEpoch() - newestSnapshot();
    return age < 0 || age > RecentSnapshot;
}

void SystemUpdates::install(const QString &kind)
{
    if (busy() || !available() || m_count == 0) {
        return;
    }
    m_wanted = kind;
    dismiss();
    if (!needsSnapshot()) {
        startInstallation();
        return;
    }
    m_creatingSnapshot = true;
    Q_EMIT changed();
    call(u"Recovery"_s, u"CreateSnapshot"_s, {tr("Before installing updates")},
         [this](const QVariant &, const QString &errorName, const QString &message) {
             m_creatingSnapshot = false;
             if (errorName.isEmpty()) {
                 startInstallation();
             } else {
                 fail({u"snapshot"_s, false, errorName, message});
             }
         });
}

void SystemUpdates::startInstallation()
{
    startJob(m_wanted, m_wanted == "prepare"_L1 ? u"PrepareOffline"_s : u"Install"_s);
}

void SystemUpdates::continueWithoutSnapshot()
{
    if (failedAction() == "snapshot"_L1 && !busy() && available()) {
        startInstallation();
    }
}

void SystemUpdates::retry()
{
    const QString action = failedAction();
    if (action == "check"_L1) {
        check();
    } else if (action == "snapshot"_L1) {
        install(m_wanted);
    } else if (m_count > 0) {
        install(action);
    } else {
        // The list is gone, for example after half of the work was done.
        check();
    }
}

void SystemUpdates::cancelOffline()
{
    dismiss();
    call(u"Updates"_s, u"CancelOffline"_s, {}, [this](const QVariant &, const QString &errorName, const QString &) {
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
