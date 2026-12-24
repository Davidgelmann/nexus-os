#pragma once

#include <QObject>
#include <QQmlEngine>

/// Saves the appearance settings to `nexus-shell.conf`. ShellSettings in every
/// NEXUS process, this one included, reads that file and follows changes.
class AppearanceWriter : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit AppearanceWriter(QObject *parent = nullptr);
    /// Writes in `directory` instead of the user's folder.
    explicit AppearanceWriter(QString directory, QObject *parent = nullptr);

    /// 0 follows the system, 1 is light, 2 is dark, as in ShellSettings.
    Q_INVOKABLE bool setColorMode(int mode);
    Q_INVOKABLE bool setReducedMotion(bool reduced);
    Q_INVOKABLE bool setReducedTransparency(bool reduced);

Q_SIGNALS:
    /// The message is translated and can be shown to the user.
    void failed(const QString &message);

private:
    bool store(const QString &key, const QVariant &value);

    QString m_directory;
};
