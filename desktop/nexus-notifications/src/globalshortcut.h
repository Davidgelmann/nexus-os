#pragma once

#include <QAction>
#include <QKeySequence>
#include <QObject>
#include <QQmlEngine>
#include <QQmlParserStatus>

/// A shortcut that works in every window, through KDE's KGlobalAccel. The user
/// can change it in System Settings, so `sequence` is only the default.
class GlobalShortcut : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)

    /// Identifies the shortcut in the user's settings. Never translate it.
    Q_PROPERTY(QString name MEMBER m_name REQUIRED)
    Q_PROPERTY(QString text MEMBER m_text REQUIRED)
    Q_PROPERTY(QString sequence MEMBER m_sequence REQUIRED)

public:
    using QObject::QObject;

    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void activated();

private:
    QString m_name;
    QString m_text;
    QString m_sequence;
    QAction m_action;
};
