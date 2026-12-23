#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QUrl>

/// Starts installed applications the way Plasma does: with a systemd scope,
/// D-Bus activation and an activation token, so the window gets focus.
class AppLauncher : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    /// Starts the application with this desktop file ID. The ".desktop" ending
    /// is optional. Returns false when no such application is installed.
    Q_INVOKABLE bool launch(const QString &desktopId);
    /// Starts one of the additional actions of a desktop file.
    Q_INVOKABLE bool launchAction(const QString &desktopId, const QString &actionName);
    /// Opens a file or address in its preferred application.
    Q_INVOKABLE void openUrl(const QUrl &url);

Q_SIGNALS:
    /// The message is translated and can be shown to the user.
    void failed(const QString &message);
};
