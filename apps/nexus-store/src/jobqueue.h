#pragma once

#include "sourcebackend.h"

#include <QAbstractListModel>
#include <QQmlEngine>

#include <chrono>

/// Changes that wait, run or went wrong. Each source works on one at a time,
/// because its package manager would refuse a second one.
class JobQueue : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by Store")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum State {
        Waiting,
        Running,
        Done,
        Failed,
    };
    Q_ENUM(State)

    enum Role {
        JobRole = Qt::UserRole + 1,
        TitleRole,
        IconRole,
        StateRole,
        FractionRole,
        StageRole,
        CancellableRole,
        ErrorRole,
    };

    struct Job {
        int id = 0;
        Operation operation;
        SourceBackend *source = nullptr;
        State state = Waiting;
        /// -1 while unknown.
        double fraction = -1;
        QString stage;
        bool cancellable = true;
        QString error;
        Outcome::Error reason = Outcome::Error::None;
    };

    using QAbstractListModel::QAbstractListModel;

    /// How long a successful job stays in the list.
    void setDisplayTime(std::chrono::milliseconds time) { m_displayTime = time; }

    void addSource(SourceBackend *source);
    /// Returns the number of the job, or 0 when the application already has one
    /// or the source is already doing the same.
    int add(SourceBackend *source, const Operation &operation);

    Q_INVOKABLE void cancel(int job);
    /// Takes a job that went wrong off the list.
    Q_INVOKABLE void dismiss(int job);

    /// The waiting or running job of an application, or null.
    [[nodiscard]] const Job *activeJob(const QString &key) const;
    [[nodiscard]] bool isActive(Operation::Kind kind, const SourceBackend *source) const;
    /// All jobs, oldest first.
    [[nodiscard]] const QList<Job> &jobs() const { return m_jobs; }

    [[nodiscard]] int count() const { return int(m_jobs.size()); }
    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void countChanged();
    /// A job of this application, or of the whole source if empty, changed.
    void jobChanged(const QString &key);
    void jobFinished(const Operation &operation, const Outcome &outcome);

private:
    void startNext(const SourceBackend *source);
    void onFinished(int job, const Outcome &outcome);
    void onProgress(int job, double fraction, const QString &stage, bool cancellable);
    void changed(qsizetype row);
    void take(qsizetype row);
    [[nodiscard]] qsizetype rowOf(int job) const;

    QList<Job> m_jobs;
    int m_lastJob = 0;
    std::chrono::milliseconds m_displayTime{4000};
};
