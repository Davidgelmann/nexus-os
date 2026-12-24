#pragma once

#include <QDBusServiceWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantMap>

/// Asks the user for a picture file with the desktop's own file dialog, through
/// the XDG desktop portal. The dialog runs in another process, so it cannot
/// block or crash the background.
class PictureChooser : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// True while a dialog is open.
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    explicit PictureChooser(QObject *parent = nullptr);

    [[nodiscard]] bool active() const { return !m_request.isEmpty(); }

    /// Shows the dialog. Does nothing while one is open.
    Q_INVOKABLE void open(const QString &title);

Q_SIGNALS:
    void activeChanged();
    void chosen(const QUrl &picture);
    /// The dialog could not be shown. The message can be shown to the user.
    void failed(const QString &message);

private Q_SLOTS:
    void handleResponse(uint response, const QVariantMap &results);

private:
    void setRequest(const QString &path);
    void fail(const QString &reason);

    /// Object path of the running portal request.
    QString m_request;
    QDBusServiceWatcher m_portal;
};
