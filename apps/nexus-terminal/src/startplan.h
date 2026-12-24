#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>

/// Decides what the first tab runs from the arguments on the command line:
/// nothing for the shell in the home folder, a folder for the shell in there,
/// anything else is a command.
class StartPlan : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    struct Plan {
        QString directory;
        QStringList command;
    };

    /// `directory` is where the terminal was started.
    [[nodiscard]] static Plan make(const QStringList &arguments, const QString &directory);

    Q_INVOKABLE [[nodiscard]] QString folder(const QStringList &arguments, const QString &directory) const;
    Q_INVOKABLE [[nodiscard]] QStringList command(const QStringList &arguments, const QString &directory) const;
};
