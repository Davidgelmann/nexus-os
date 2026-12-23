#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>

/// Read-only facts about the running system. A value that cannot be read is
/// empty (or 0 for memory); the interface shows it as unavailable.
class SystemInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString osName READ osName CONSTANT)
    Q_PROPERTY(QString kernelVersion READ kernelVersion CONSTANT)
    Q_PROPERTY(QString architecture READ architecture CONSTANT)
    Q_PROPERTY(qint64 memoryTotalBytes READ memoryTotalBytes CONSTANT)
    Q_PROPERTY(QString displayPlatform READ displayPlatform CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)

public:
    explicit SystemInfo(QObject *parent = nullptr);

    [[nodiscard]] QString osName() const { return m_osName; }
    [[nodiscard]] QString kernelVersion() const;
    [[nodiscard]] QString architecture() const;
    [[nodiscard]] qint64 memoryTotalBytes() const { return m_memoryTotalBytes; }
    [[nodiscard]] QString displayPlatform() const;
    [[nodiscard]] QString qtVersion() const;

private:
    QString m_osName;
    qint64 m_memoryTotalBytes = 0;
};
