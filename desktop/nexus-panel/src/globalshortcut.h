#pragma once

#include <QAction>
#include <QKeySequence>
#include <QObject>
#include <QQmlEngine>
#include <QQmlParserStatus>

/// A keyboard shortcut that works everywhere in the session. KWin handles it,
/// and the user can change it in the system settings.
class GlobalShortcut : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT

    /// Fixed name under which the user's choice is stored.
    Q_PROPERTY(QString name MEMBER m_name REQUIRED)
    /// Shown in the system settings.
    Q_PROPERTY(QString description MEMBER m_description REQUIRED)
    /// Default keys, for example "Meta+A".
    Q_PROPERTY(QString keys MEMBER m_keys REQUIRED)

public:
    explicit GlobalShortcut(QObject *parent = nullptr);

    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void triggered();

private:
    QString m_name;
    QString m_description;
    QString m_keys;
    QAction m_action;
};
