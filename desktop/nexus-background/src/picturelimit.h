#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QSize>
#include <QUrl>

/// Keeps pictures away whose decoded size has no sensible limit.
class PictureLimit : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    /// False when filling `screen` with this picture takes more than 256 MB,
    /// Qt's own limit for a picture file. A thin strip needs gigabytes, which
    /// Qt does not check. Reads only the header of the file.
    Q_INVOKABLE [[nodiscard]] bool allows(const QUrl &picture, const QSize &screen) const;
};
