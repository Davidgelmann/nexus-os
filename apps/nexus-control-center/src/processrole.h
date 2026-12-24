#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>

/// What a process does for the session, so that ending an important one can come
/// with a clear warning. Goes by the name only, which is enough for a warning.
class ProcessRole : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Only holds the enum")

public:
    enum Role {
        Program,
        /// A visible or audible part of the desktop.
        Desktop,
        /// Without it the user is logged out or cannot go on working.
        Session
    };
    Q_ENUM(Role)

    [[nodiscard]] static Role of(const QString &name);
};
