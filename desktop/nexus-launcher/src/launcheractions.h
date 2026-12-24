#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QUrl>

/// What results other than applications do.
class LauncherActions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    /// Address of a web search. The text is the only thing sent.
    Q_INVOKABLE [[nodiscard]] static QUrl webSearchUrl(const QString &text);

    /// The NEXUS settings, otherwise those of Plasma, or empty if neither is
    /// installed.
    Q_INVOKABLE [[nodiscard]] QString settingsApp() const;
    /// Opens one page of Plasma's system settings.
    Q_INVOKABLE void openSystemSettings(const QString &module);
    Q_INVOKABLE void copyText(const QString &text);

Q_SIGNALS:
    /// The message is translated and can be shown to the user.
    void failed(const QString &message);
};
