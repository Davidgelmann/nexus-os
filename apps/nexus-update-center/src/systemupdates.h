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
    /// A restore at the next restart would remove what is installed now.
    Q_PROPERTY(bool restorePending READ restorePending NOTIFY changed)
    /// Unix time of the newest snapshot, 0: none.
    Q_PROPERTY(qint64 newestSnapshot READ newestSnapshot NOTIFY changed)

    Q_PROPERTY(bool snapshotFirst READ snapshotFirst WRITE setSnapshotFirst NOTIFY changed)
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
        Available,
        /// Creating the snapshot before an installation.
        Snapshot,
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
    [[nodiscard]] bool busy() const override { return m_creatingSnapshot || ServiceState::busy(); }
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
    [[nodiscard]] qint64 newestSnapshot() const;

    [[nodiscard]] bool snapshotFirst() const { return m_snapshotFirst; }
    void setSnapshotFirst(bool enabled);
    [[nodiscard]] bool automaticCheck() const { return m_automaticCheck; }
    void setAutomaticCheck(bool enabled);

    Q_INVOKABLE void check();
    /// Downloads now and installs during the next restart.
    Q_INVOKABLE void prepareOffline() { install(QStringLiteral("prepare")); }
    Q_INVOKABLE void installNow() { install(QStringLiteral("install")); }
    Q_INVOKABLE void cancelOffline();
    /// Does what failed again.
    Q_INVOKABLE void retry();
    /// After a snapshot failed.
    Q_INVOKABLE void continueWithoutSnapshot();

Q_SIGNALS:
    void updatesChanged();
    void checkStarted();

protected:
    [[nodiscard]] QString normalKind(const QString &kind) const override;
    void valuesUpdated() override;

private:
    [[nodiscard]] bool needsSnapshot() const;
    void install(const QString &kind);
    void startInstallation();
    void checkAutomatically();

    QVariantList m_updates;
    QVariantList m_groups;
    int m_count = 0;
    int m_securityCount = 0;
    bool m_recoveryReady = false;
    QVariantMap m_recoveryValues;
    bool m_snapshotFirst = true;
    bool m_automaticCheck = false;
    bool m_automaticCheckDone = false;
    bool m_creatingSnapshot = false;
    /// "prepare" or "install", for the time a snapshot takes and for retry().
    QString m_wanted;
    QTimer m_automaticCheckTimer;
};
