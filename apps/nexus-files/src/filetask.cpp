#include "filetask.h"

#include "filenames.h"
#include "jobprompter.h"
#include "kioerrors.h"

#include <KJob>
#include <KJobUiDelegate>

#include <QLoggingCategory>
#include <QTimer>

#include <chrono>

Q_LOGGING_CATEGORY(lcTask, "nexus.files.task")

namespace
{

constexpr auto ShowAfter = std::chrono::milliseconds(500);

bool isAllowed(const JobQuestion &question, FileTask::Answer answer)
{
    switch (answer) {
    case FileTask::Answer::KeepBoth:
        return question.canKeepBoth;
    case FileTask::Answer::Replace:
        return question.canReplace;
    case FileTask::Answer::Skip:
        return question.canSkip;
    case FileTask::Answer::Retry:
        return question.canRetry;
    case FileTask::Answer::Cancel:
        return true;
    }
    return false;
}

} // namespace

FileTask::FileTask(QString title, QObject *parent)
    : QObject(parent)
    , m_title(std::move(title))
{
}

void FileTask::addStep(Step step)
{
    m_steps.push_back(std::move(step));
}

void FileTask::addNextStep(Step step)
{
    m_steps.push_front(std::move(step));
}

void FileTask::start()
{
    QTimer::singleShot(ShowAfter, this, [this] {
        m_showing = true;
        Q_EMIT showingChanged();
    });
    // Later, so the caller can connect to `finished` first.
    QMetaObject::invokeMethod(this, &FileTask::runNext, Qt::QueuedConnection);
}

void FileTask::runNext()
{
    while (!m_ended && !m_steps.empty()) {
        const Step step = std::move(m_steps.front());
        m_steps.pop_front();
        KJob *job = step();
        if (job == nullptr) {
            ++m_finishedSteps;
            continue;
        }
        m_job = job;
        // The delegate belongs to the job and is deleted with it.
        auto *delegate = new KJobUiDelegate;
        new JobPrompter(this, delegate);
        job->setUiDelegate(delegate);
        connect(job, &KJob::result, this, &FileTask::handleResult);
        connect(job, &KJob::description, this,
                [this](KJob * /*job*/, const QString & /*title*/, const QPair<QString, QString> &source) {
                    const QString name = filenames::forDisplay(source.second.section(u'/', -1));
                    if (name != m_detail) {
                        m_detail = name;
                        Q_EMIT detailChanged();
                    }
                });
        connect(job, &KJob::percentChanged, this, [this](KJob * /*job*/, unsigned long percent) {
            const auto steps = static_cast<double>(m_steps.size()) + 1.0 + m_finishedSteps;
            setPercent(static_cast<int>((100.0 * m_finishedSteps + static_cast<double>(percent)) / steps));
        });
        return;
    }
    finish(m_errorText.isEmpty() ? Outcome::Done : Outcome::Failed);
}

void FileTask::handleResult(KJob *job)
{
    m_job = nullptr;
    ++m_finishedSteps;
    const bool stopped = job->error() == KJob::KilledJobError;
    if (stopped && !std::exchange(m_skipStep, false)) {
        finish(Outcome::Cancelled);
        return;
    }
    if (!stopped && job->error() != KJob::NoError) {
        qCWarning(lcTask) << m_title << "failed:" << job->error() << job->errorString();
        if (m_errorText.isEmpty()) {
            m_errorText = kioerrors::text(*job);
        }
        if (!m_continueAfterError) {
            finish(Outcome::Failed);
            return;
        }
    }
    runNext();
}

void FileTask::finish(Outcome outcome)
{
    if (m_ended) {
        return;
    }
    m_ended = true;
    m_outcome = outcome;
    if (m_question) {
        m_question.reset();
        m_reply = {};
        Q_EMIT questionChanged();
    }
    Q_EMIT finished();
    deleteLater();
}

void FileTask::cancel()
{
    m_steps.clear();
    m_skipStep = false;
    if (m_question) {
        answer(Answer::Cancel, false);
    } else if (m_job) {
        m_job->kill(KJob::EmitResult);
    } else {
        finish(Outcome::Cancelled);
    }
}

void FileTask::ask(const JobQuestion &question, Reply reply)
{
    const auto remembered = m_remembered.constFind(static_cast<int>(question.kind));
    if (remembered != m_remembered.cend() && isAllowed(question, *remembered)) {
        reply(*remembered);
        return;
    }
    m_question = question;
    m_reply = std::move(reply);
    Q_EMIT questionChanged();
}

void FileTask::answer(Answer answer, bool applyToAll)
{
    if (!m_question || !isAllowed(*m_question, answer)) {
        return;
    }
    // Trying again for ever is not an answer for all.
    if (applyToAll && answer != Answer::Cancel && answer != Answer::Retry) {
        m_remembered.insert(static_cast<int>(m_question->kind), answer);
    }
    m_question.reset();
    const Reply reply = std::exchange(m_reply, {});
    Q_EMIT questionChanged();
    reply(answer);
}

void FileTask::setPercent(int percent)
{
    if (m_percent != percent) {
        m_percent = percent;
        Q_EMIT percentChanged();
    }
}
