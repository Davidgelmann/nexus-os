#pragma once

#include "servicestate.h"

/// State of the system package updates, from the services Updates and Recovery.
class SystemUpdates : public ServiceState
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(SystemUpdates::Phase phase READ phase NOTIFY changed)
    /// Updates that can be installed.
    Q_PROPERTY(int count READ count NOTIFY updatesChanged)
    Q_PROPERTY(int securityCount READ securityCount NOTIFY updatesChanged)
    /// { kind, packages: [{ name, version, summary }] }, most urgent first. The
    /// kinds are security, bugfix, enhancement, normal and blocked.
    Q_PROPERTY(QVariantList groups READ groups NOTIFY updatesChanged)
    /// Unix time, 0: never.
    Q_PROPERTY(qint64 lastChecked READ lastChecked NOTIFY changed)
    Q_PROPERTY(bool rebootRequired READ rebootRequired NOTIFY changed)

    Q_PROPERTY(bool recoveryReady READ recoveryReady WRITE setRecoveryReady NOTIFY changed)
    Q_PROPERTY(QVariantMap recoveryValues READ recoveryValues WRITE setRecoveryValues NOTIFY changed)
    Q_PROPERTY(bool recoverySupported READ recoverySupported NOTIFY changed)
    /// The next restart goes back to a snapshot.
    Q_PROPERTY(bool restorePending READ restorePending NOTIFY changed)
    /// Snapshot that runs instead of the installed system because the person
    /// chose it in the boot menu, or empty.
    Q_PROPERTY(QString bootedSnapshot READ bootedSnapshot NOTIFY changed)
    /// Unix time of that snapshot, 0: unknown.
    Q_PROPERTY(qint64 bootedSnapshotTime READ bootedSnapshotTime NOTIFY changed)
    /// What is installed now would be gone after the next restart, and the
    /// Recovery service makes APT refuse it.
    Q_PROPERTY(bool installBlocked READ installBlocked NOTIFY changed)
    /// Unix time of the newest snapshot, 0: none.
    Q_PROPERTY(qint64 newestSnapshot READ newestSnapshot NOTIFY changed)

    /// Check once if the last check is older than a day.
    Q_PROPERTY(bool automaticCheck READ automaticCheck WRITE setAutomaticCheck NOTIFY changed)

public:
    enum Phase {
        Connecting,
        /// The NEXUS service or PackageKit does not answer.
        Unavailable,
        NotChecked,
        Checking,
        UpToDate,
        /// No updates are known, but the last check failed or is long ago.
        Outdated,
        Available,
        /// The service was asked and may be waiting for the user's password.
        Starting,
        Downloading,
        Installing,
        /// A job of another program.
        Working,
        /// Installs during the next restart.
        Prepared,
        RestartRequired,
        Failed,
    };
    Q_ENUM(Phase)

    explicit SystemUpdates(QObject *parent = nullptr);

    [[nodiscard]] Phase phase() const;
    [[nodiscard]] int count() const { return m_count; }
    [[nodiscard]] int securityCount() const { return m_securityCount; }
    [[nodiscard]] QVariantList groups() const { return m_groups; }
    [[nodiscard]] qint64 lastChecked() const;
    [[nodiscard]] bool rebootRequired() const;

    [[nodiscard]] bool recoveryReady() const { return m_recoveryReady; }
    void setRecoveryReady(bool ready);
    [[nodiscard]] QVariantMap recoveryValues() const { return m_recoveryValues; }
    void setRecoveryValues(const QVariantMap &values);
    [[nodiscard]] bool recoverySupported() const;
    [[nodiscard]] bool restorePending() const;
    [[nodiscard]] QString bootedSnapshot() const;
    [[nodiscard]] qint64 bootedSnapshotTime() const;
    [[nodiscard]] bool installBlocked() const { return restorePending() || !bootedSnapshot().isEmpty(); }
    [[nodiscard]] qint64 newestSnapshot() const;

    [[nodiscard]] bool automaticCheck() const { return m_automaticCheck; }
    void setAutomaticCheck(bool enabled);

    Q_INVOKABLE void check();
    /// Downloads now and installs during the next restart.
    Q_INVOKABLE void prepareOffline() { install(QStringLiteral("prepare")); }
    Q_INVOKABLE void installNow() { install(QStringLiteral("install")); }
    Q_INVOKABLE void cancelOffline();
    /// Does what failed again.
    Q_INVOKABLE void retry();

Q_SIGNALS:
    void updatesChanged();
    void checkStarted();

protected:
    [[nodiscard]] QString normalKind(const QString &kind) const override;
    void valuesUpdated() override;
    void jobEnded(const QString &kind, bool success) override;

private:
    [[nodiscard]] bool checkIsCurrent() const;
    void install(const QString &kind);
    void checkAutomatically();

    QVariantList m_updates;
    QVariantList m_groups;
    int m_count = 0;
    int m_securityCount = 0;
    bool m_recoveryReady = false;
    QVariantMap m_recoveryValues;
    bool m_automaticCheck = false;
    bool m_automaticCheckDone = false;
    /// The last check that this program saw did not succeed.
    bool m_checkFailed = false;
    QTimer m_automaticCheckTimer;
};
