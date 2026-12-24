#pragma once

#include "entry.h"

#include <QFuture>
#include <QObject>

/// A change that a source can make.
struct Operation {
    enum class Kind {
        Install,
        Remove,
        Refresh,
        AddFlathub,
    };
    Kind kind = Kind::Install;
    /// Empty for Refresh and AddFlathub.
    Entry entry;
    /// Other packages that the person agreed to remove.
    QStringList confirmed;
    bool deleteData = false;
};

/// How an operation ended.
struct Outcome {
    enum class Error {
        None,
        Cancelled,
        NotAuthorized,
        NoNetwork,
        NoSpace,
        Busy,
        NotFound,
        NotAvailable,
        /// `packages` are needed by the system.
        Essential,
        /// `packages` would be removed without the person's agreement.
        WouldRemove,
        Failed,
    };
    Error error = Error::None;
    /// Message of the service, in English.
    QString details;
    QStringList packages;
};

/// Result as a sentence for the person, or empty when there was no error.
[[nodiscard]] QString describe(const Outcome &outcome, const Operation &operation);

/// Further effects of removing an application.
struct RemovalPlan {
    /// Other packages that would go too.
    QStringList packages;
    /// The part of them, or the application itself, that the system needs.
    QStringList essential;
    /// Set when the effects could not be found out.
    Outcome outcome;
};

struct InstalledApplication {
    QString version;
    quint64 bytes = 0;
    QString name;
    QString summary;
    QString icon;
};

/// What only the source knows about an application. 0 is an unknown size.
struct OfferDetails {
    EntryTexts texts;
    quint64 downloadBytes = 0;
    quint64 installedBytes = 0;
};

/// A place that applications come from. It works with jobs that JobQueue
/// numbers, and it never waits.
class SourceBackend : public QObject
{
    Q_OBJECT

public:
    enum State {
        Checking,
        Ready,
        Unavailable,
    };
    Q_ENUM(State)

    using QObject::QObject;

    [[nodiscard]] virtual QString id() const = 0;
    [[nodiscard]] virtual State state() const = 0;
    /// By the handle that offers use.
    [[nodiscard]] virtual QHash<QString, InstalledApplication> installed() const = 0;

    [[nodiscard]] virtual QFuture<OfferDetails> details(const Entry &entry) = 0;
    /// Applications that the catalogue on disk may not have.
    [[nodiscard]] virtual QFuture<QList<Entry>> search(const QString &text) = 0;
    [[nodiscard]] virtual QFuture<RemovalPlan> planRemoval(const Entry &entry) = 0;

    /// `finished` follows exactly once.
    virtual void start(int job, const Operation &operation) = 0;
    /// Does nothing for a job that is not running.
    virtual void cancel(int job) = 0;

Q_SIGNALS:
    void stateChanged();
    void installedChanged();
    /// `fraction` is 0 to 1, or -1 while unknown.
    void progress(int job, double fraction, const QString &stage, bool cancellable);
    void finished(int job, const Outcome &outcome);
};
