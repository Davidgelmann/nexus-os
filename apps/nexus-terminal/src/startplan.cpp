#include "startplan.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

using namespace Qt::StringLiterals;

StartPlan::Plan StartPlan::make(const QStringList &arguments, const QString &directory)
{
    if (arguments.isEmpty()) {
        return {.directory = QDir::homePath(), .command = {}};
    }
    if (arguments.size() == 1) {
        const QString &argument = arguments.constFirst();
        const QUrl url(argument);
        const QString path = url.isLocalFile() ? url.toLocalFile() : QDir(directory).absoluteFilePath(argument);
        if (!argument.isEmpty() && QFileInfo(path).isDir()) {
            return {.directory = QDir::cleanPath(path), .command = {}};
        }
        // Some programs pass "-e" one string with the whole command.
        if (argument.contains(u' ') && QStandardPaths::findExecutable(argument).isEmpty()) {
            return {.directory = directory, .command = QProcess::splitCommand(argument)};
        }
    }
    return {.directory = directory, .command = arguments};
}

QString StartPlan::folder(const QStringList &arguments, const QString &directory) const
{
    return make(arguments, directory).directory;
}

QStringList StartPlan::command(const QStringList &arguments, const QString &directory) const
{
    return make(arguments, directory).command;
}
