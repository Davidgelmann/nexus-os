#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <optional>

struct Job {
    QString id;
    /// Kind from this program if it started the job, otherwise from the service.
    QString kind;
    /// 0..1, or -1 while unknown.
    double fraction = -1;
    QString stage;
    bool cancellable = false;
};

struct JobResult {
    QString kind;
    bool success = false;
    /// Last part of the D-Bus error name, or "Interrupted".
    QString error;
    QString message;
};

/// Follows the jobs of one service. It joins three sources that can arrive in
/// any order: the reply to our call, the signals and the Jobs property.
class JobTracker : public QObject
{
    Q_OBJECT

public:
    explicit JobTracker(QObject *parent = nullptr);

    /// False when the service is gone. Its jobs are kept until it returns.
    void setReady(bool ready);
    void setJobs(const QVariantList &jobs);

    /// A call that returns a job was sent. accept() or reject() has to follow.
    void expect(const QString &kind);
    void accept(const QString &id);
    void reject();
    [[nodiscard]] bool expecting() const { return m_expecting; }
    [[nodiscard]] QString expectedKind() const { return m_expectedKind; }

    void progress(const QString &id, double fraction, const QString &stage);
    void finish(const QString &id, bool success, const QString &error, const QString &message);

    /// The job to show: ours if there is one, otherwise the oldest.
    [[nodiscard]] std::optional<Job> current() const;

    /// How long a job may be missing from Jobs before it counts as interrupted.
    /// JobFinished and the property change can come in either order.
    void setGrace(int milliseconds) { m_grace.setInterval(milliseconds); }

Q_SIGNALS:
    void changed();
    void finished(const JobResult &result);

private:
    struct Entry {
        Job job;
        bool listed = false;
        bool missing = false;
    };
    struct Held {
        QString id;
        JobResult result;
    };

    [[nodiscard]] Entry *find(const QString &id);
    void complete(const QString &id, const JobResult &result);
    void releaseHeld();
    void dropMissing();

    QList<Entry> m_jobs;
    /// Jobs that ended but may still be in an old value of the property.
    QStringList m_ended;
    /// Jobs that ended while a reply was open: one of them may be ours.
    QList<Held> m_held;
    std::optional<QVariantList> m_lastList;
    QString m_ownId;
    QString m_expectedKind;
    bool m_expecting = false;
    bool m_ready = false;
    QTimer m_grace;
};
