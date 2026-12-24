#pragma once

#include <QObject>
#include <QQmlEngine>

/// This program's own settings, in ~/.config/nexus-os/update-center.conf.
class UpdateOptions : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool automaticCheck READ automaticCheck WRITE setAutomaticCheck NOTIFY changed)
    Q_PROPERTY(bool snapshotFirst READ snapshotFirst WRITE setSnapshotFirst NOTIFY changed)
    /// Time of the failed installation during a restart that the user has seen.
    Q_PROPERTY(qint64 seenFailure READ seenFailure WRITE setSeenFailure NOTIFY changed)

public:
    explicit UpdateOptions(QObject *parent = nullptr);

    [[nodiscard]] bool automaticCheck() const { return m_automaticCheck; }
    void setAutomaticCheck(bool enabled);
    [[nodiscard]] bool snapshotFirst() const { return m_snapshotFirst; }
    void setSnapshotFirst(bool enabled);
    [[nodiscard]] qint64 seenFailure() const { return m_seenFailure; }
    void setSeenFailure(qint64 time);

Q_SIGNALS:
    void changed();

private:
    void store(const QString &key, const QVariant &value);

    QString m_path;
    bool m_automaticCheck = true;
    bool m_snapshotFirst = true;
    qint64 m_seenFailure = 0;
};
