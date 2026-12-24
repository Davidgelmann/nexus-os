#pragma once

#include <QObject>
#include <QQmlEngine>

/// What the system does on its own, only read: Ubuntu's unattended upgrades and
/// the result of the last installation during a restart. Also opens the Control
/// Center's recovery page.
class SystemStatus : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// File that PackageKit writes after an installation during a restart.
    Q_PROPERTY(QString offlineResultFile READ offlineResultFile WRITE setOfflineResultFile NOTIFY changed)

    Q_PROPERTY(Unattended unattended READ unattended NOTIFY changed)
    /// Unix time of the last installation during a restart, 0: none known.
    Q_PROPERTY(qint64 offlineTime READ offlineTime NOTIFY changed)
    Q_PROPERTY(bool offlineSucceeded READ offlineSucceeded NOTIFY changed)
    /// PackageKit's reason for a failure, for details.
    Q_PROPERTY(QString offlineError READ offlineError NOTIFY changed)
    Q_PROPERTY(bool canOpenRecovery READ canOpenRecovery NOTIFY changed)

public:
    enum Unattended {
        Unknown,
        NotInstalled,
        Off,
        On,
    };
    Q_ENUM(Unattended)

    struct OfflineResult {
        bool valid = false;
        bool success = false;
        QString error;
    };

    explicit SystemStatus(QObject *parent = nullptr);

    [[nodiscard]] QString offlineResultFile() const { return m_offlineResultFile; }
    void setOfflineResultFile(const QString &path);
    [[nodiscard]] Unattended unattended() const { return m_unattended; }
    [[nodiscard]] qint64 offlineTime() const { return m_offlineTime; }
    [[nodiscard]] bool offlineSucceeded() const { return m_offline.success; }
    [[nodiscard]] QString offlineError() const { return m_offline.error; }
    [[nodiscard]] bool canOpenRecovery() const { return !m_controlCenter.isEmpty(); }

    Q_INVOKABLE void refresh();
    /// False if the program could not be started.
    Q_INVOKABLE [[nodiscard]] bool openRecovery() const;

    /// Output of `apt-config dump`.
    [[nodiscard]] static Unattended parseAptConfig(const QByteArray &dump);
    [[nodiscard]] static OfflineResult parseOfflineResult(const QByteArray &data);

Q_SIGNALS:
    void changed();

private:
    void readUnattended();

    QString m_offlineResultFile;
    Unattended m_unattended = Unknown;
    OfflineResult m_offline;
    qint64 m_offlineTime = 0;
    QString m_controlCenter;
};
