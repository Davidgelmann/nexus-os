#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>

#include <chrono>

/// Ends processes of the user. A process is held by a pidfd from the check to
/// the signal, so a signal never reaches a new process with the same PID.
class ProcessControl : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    enum Error {
        /// It belongs to someone else, or it is this program.
        NotAllowed,
        Failed
    };
    Q_ENUM(Error)

    using QObject::QObject;

    /// Asks the process to end, or ends it at once with `force`. One of the
    /// signals below follows.
    Q_INVOKABLE void end(int pid, quint64 startTime, bool force);

    void setPatience(std::chrono::milliseconds patience) { m_patience = patience; }

Q_SIGNALS:
    /// It is gone, or was gone already.
    void ended(int pid);
    /// It still runs some seconds after the signal.
    void stillRunning(int pid, quint64 startTime, bool forced);
    void failed(int pid, ProcessControl::Error error);

private:
    void watch(int descriptor, int pid, quint64 startTime, bool forced);

    std::chrono::milliseconds m_patience = std::chrono::seconds(4);
};
