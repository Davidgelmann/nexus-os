#pragma once

#include "jobtracker.h"

#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

#include <functional>

/// What Updates and Flatpak have in common: values that come and go, jobs, and
/// the last failure. It never touches D-Bus itself. QML hands in the service's
/// values and signals, carries out `callRequested` and answers with reply().
class ServiceState : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(bool ready READ ready WRITE setReady NOTIFY changed)
    Q_PROPERTY(QVariantMap values READ values WRITE setValues NOTIFY changed)
    /// Still waiting for the first answer, so nothing is known to be wrong.
    Q_PROPERTY(bool connecting READ connecting NOTIFY changed)
    /// The service answers, and what it depends on does too.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// Work is running or about to start, so no other can.
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(double fraction READ fraction NOTIFY changed)
    Q_PROPERTY(QString stage READ stage NOTIFY changed)
    Q_PROPERTY(bool cancellable READ cancellable NOTIFY changed)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY changed)

    /// What failed last, or empty. A job kind.
    Q_PROPERTY(QString failedAction READ failedAction NOTIFY changed)
    Q_PROPERTY(QString failureName READ failureName NOTIFY changed)
    Q_PROPERTY(QString failureMessage READ failureMessage NOTIFY changed)
    /// What the user stopped last, or empty.
    Q_PROPERTY(QString cancelledAction READ cancelledAction NOTIFY changed)
    /// A small request that failed while the state stays as it was:
    /// "cancel-job", "cancel-offline", or empty.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    [[nodiscard]] bool ready() const { return m_ready; }
    void setReady(bool ready);
    [[nodiscard]] QVariantMap values() const { return m_values; }
    void setValues(const QVariantMap &values);
    [[nodiscard]] bool connecting() const { return !m_ready && m_connectTimer.isActive(); }
    [[nodiscard]] bool available() const;
    [[nodiscard]] virtual bool busy() const;
    [[nodiscard]] double fraction() const;
    [[nodiscard]] QString stage() const;
    [[nodiscard]] bool cancellable() const;
    [[nodiscard]] bool cancelling() const { return m_cancelling; }
    [[nodiscard]] QString failedAction() const { return m_failure.kind; }
    [[nodiscard]] QString failureName() const { return m_failure.error; }
    [[nodiscard]] QString failureMessage() const { return m_failure.message; }
    [[nodiscard]] QString cancelledAction() const { return m_cancelledAction; }
    [[nodiscard]] QString problem() const { return m_problem; }

    /// For NexusService.notified, which hands over a JavaScript array.
    Q_INVOKABLE void notified(const QString &name, const QJSValue &arguments);
    Q_INVOKABLE void signalReceived(const QString &name, const QVariantList &arguments);
    /// `errorName` is empty if the call worked.
    Q_INVOKABLE void reply(int token, const QVariant &result, const QString &errorName, const QString &errorMessage);
    Q_INVOKABLE void cancelJob();
    /// Forgets the last failure, cancellation and problem.
    Q_INVOKABLE void dismiss();

    /// For tests.
    void setTimeouts(int connectMilliseconds, int graceMilliseconds);

Q_SIGNALS:
    void changed();
    void callRequested(const QString &method, const QVariantList &arguments, int token);
    void jobSucceeded(const QString &kind);

protected:
    using Callback = std::function<void(const QVariant &result, const QString &errorName, const QString &message)>;

    explicit ServiceState(QObject *parent);
    void call(const QString &method, const QVariantList &arguments, const Callback &callback);
    /// Calls a method that returns a job.
    void startJob(const QString &kind, const QString &method, const QVariantList &arguments = {});
    void fail(const JobResult &failure);
    void setProblem(const QString &problem);
    /// Name for the job kind of the service, which other programs can start.
    [[nodiscard]] virtual QString normalKind(const QString &kind) const = 0;
    /// Called after the values changed, before `changed`.
    virtual void valuesUpdated() {}
    /// Called when the service went away.
    virtual void readyLost() {}
    /// Called for the end of every job, also one that could not start.
    virtual void jobEnded(const QString & /*kind*/, bool /*success*/) {}
    [[nodiscard]] const JobTracker &jobs() const { return m_jobs; }
    /// Kind of the running job after normalKind(), or empty.
    [[nodiscard]] QString jobKind() const;

private:
    void sync();
    void onFinished(const JobResult &result);

    bool m_ready = false;
    QVariantMap m_values;
    JobTracker m_jobs;
    QTimer m_connectTimer;
    JobResult m_failure;
    QString m_cancelledAction;
    QString m_problem;
    bool m_cancelling = false;
    QHash<int, Callback> m_calls;
    int m_lastToken = 0;
};
