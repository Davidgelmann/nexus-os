#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

/// Installed applications that can open a kind of file.
class OpenWith : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    using QObject::QObject;

    /// { id, label } objects, the preferred application first.
    [[nodiscard]] Q_INVOKABLE QVariantList applications(const QString &mimeType) const;
    Q_INVOKABLE void open(const QList<QUrl> &urls, const QString &desktopId);
    /// Another window of this program.
    Q_INVOKABLE void openWindow(const QUrl &folder);

Q_SIGNALS:
    void failed(const QString &message);
};
