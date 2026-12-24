#pragma once

#include <KIO/Global>
#include <KIO/JobUiDelegateExtension>

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QSet>
#include <QUrl>

#include <deque>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

class KJob;

/// Something a running job must know from the user.
struct JobQuestion {
    enum class Kind {
        FileConflict,
        FolderConflict,
        Error
    };

    Kind kind = Kind::Error;
    QString text;
    /// Size and date of the item that arrives and of the one already there.
    QString sourceDetails;
    QString targetDetails;
    bool canReplace = false;
    bool canKeepBoth = false;
    bool canSkip = false;
    bool canRetry = false;
    bool canApplyToAll = false;
};

/// One file operation as the user sees it, for example "Copying 3 items". Runs
/// KIO jobs one after the other, and holds the question that the current job
/// waits for. Deletes itself after `finished`.
class FileTask : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by FileOperations")

    Q_PROPERTY(QString title READ title CONSTANT)
    /// Name of the file in progress.
    Q_PROPERTY(QString detail READ detail NOTIFY detailChanged)
    /// 0 to 100, or -1 while the amount of work is not known.
    Q_PROPERTY(int percent READ percent NOTIFY percentChanged)
    /// Turns true after a moment, so short tasks do not flash by.
    Q_PROPERTY(bool showing READ showing NOTIFY showingChanged)

public:
    enum class Answer {
        KeepBoth,
        Replace,
        Skip,
        Retry,
        Cancel
    };
    Q_ENUM(Answer)

    enum class Outcome {
        Done,
        Failed,
        Cancelled
    };

    /// Makes the next job. May return null when there is nothing to do.
    using Step = std::function<KJob *()>;
    using Reply = std::function<void(Answer)>;

    explicit FileTask(QString title, QObject *parent = nullptr);

    [[nodiscard]] QString title() const { return m_title; }
    [[nodiscard]] QString detail() const { return m_detail; }
    [[nodiscard]] int percent() const { return m_percent; }
    [[nodiscard]] bool showing() const { return m_showing; }

    void addStep(Step step);
    /// Runs this step directly after the current one.
    void addNextStep(Step step);
    /// Go on with the other steps after one failed.
    void setContinueAfterError(bool value) { m_continueAfterError = value; }
    void start();

    Q_INVOKABLE void cancel();

    [[nodiscard]] const std::optional<JobQuestion> &question() const { return m_question; }
    void ask(const JobQuestion &question, Reply reply);
    void answer(Answer answer, bool applyToAll);
    /// Whether this file may be replaced. False when it was already answered
    /// with "replace" once, because KIO asks again if that did not work.
    [[nodiscard]] bool wasReplaced(const QString &path) const { return m_replaced.contains(path); }
    void noteReplaced(const QString &path) { m_replaced.insert(path); }
    [[nodiscard]] bool hasMoreSteps() const { return !m_steps.empty(); }
    /// The next cancellation only ends the current step.
    void skipStep() { m_skipStep = true; }

    /// What was created or moved, for undo: from and to.
    void record(const QUrl &from, const QUrl &to) { m_records.emplace_back(from, to); }
    [[nodiscard]] const std::vector<std::pair<QUrl, QUrl>> &records() const { return m_records; }
    [[nodiscard]] bool replacedAnything() const { return !m_replaced.isEmpty(); }

    [[nodiscard]] Outcome outcome() const { return m_outcome; }
    [[nodiscard]] QString errorText() const { return m_errorText; }

Q_SIGNALS:
    void detailChanged();
    void percentChanged();
    void showingChanged();
    void questionChanged();
    void finished();

private:
    void runNext();
    void handleResult(KJob *job);
    void finish(Outcome outcome);
    void setPercent(int percent);

    QString m_title;
    QString m_detail;
    int m_percent = -1;
    bool m_showing = false;

    std::deque<Step> m_steps;
    int m_finishedSteps = 0;
    QPointer<KJob> m_job;
    bool m_continueAfterError = false;
    bool m_skipStep = false;
    bool m_ended = false;

    std::optional<JobQuestion> m_question;
    Reply m_reply;
    QHash<int, Answer> m_remembered;
    QSet<QString> m_replaced;
    std::vector<std::pair<QUrl, QUrl>> m_records;

    Outcome m_outcome = Outcome::Done;
    QString m_errorText;
};
