#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>

/// Writes `content` to root/path and makes the folders above it.
inline bool writeFixture(const QString &root, const QString &path, const QByteArray &content)
{
    const QString full = root + u'/' + path;
    if (!QDir().mkpath(QFileInfo(full).path())) {
        return false;
    }
    QFile file(full);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}
