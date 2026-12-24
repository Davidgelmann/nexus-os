#include "livesession.h"

#include <QFile>
#include <QFileInfo>

bool isLiveSession(const QString &casperFolder, const QString &commandLineFile)
{
    if (QFileInfo(casperFolder).isDir()) {
        return true;
    }
    QFile file(commandLineFile);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    // The kernel limits its command line to a few kilobytes.
    constexpr qint64 maximumLength = 65536;
    return file.read(maximumLength).simplified().split(' ').contains("boot=casper");
}
