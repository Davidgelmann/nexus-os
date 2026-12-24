#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>

/// Facts about this system that every user may read, from os-release and /proc.
class SystemInformation : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString version READ version CONSTANT)
    /// The distribution that NEXUS is built on.
    Q_PROPERTY(QString base READ base CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(QString processor READ processor CONSTANT)
    Q_PROPERTY(QString memory READ memory CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString frameworksVersion READ frameworksVersion CONSTANT)
    /// Address of the licence text, or empty when it is not installed.
    Q_PROPERTY(QUrl license READ license CONSTANT)

public:
    explicit SystemInformation(QObject *parent = nullptr);
    /// Reads the files below `root` instead of "/".
    explicit SystemInformation(const QString &root, QObject *parent = nullptr);

    [[nodiscard]] QString version() const;
    [[nodiscard]] QString base() const;
    [[nodiscard]] static QString kernel();
    [[nodiscard]] QString processor() const { return m_processor; }
    [[nodiscard]] QString memory() const;
    [[nodiscard]] static QString qtVersion();
    [[nodiscard]] static QString frameworksVersion();
    [[nodiscard]] QUrl license() const;

    Q_INVOKABLE [[nodiscard]] static QString formatBytes(double bytes);

private:
    QString m_root;
    QHash<QString, QString> m_release;
    QString m_processor;
    qint64 m_memory = 0;
};
