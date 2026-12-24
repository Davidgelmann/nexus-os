#include "aptsource.h"

#include "essentialpackages.h"

#include <Daemon>
#include <Details>

#include <QLocale>
#include <QLoggingCategory>
#include <QPromise>

#include <chrono>
#include <memory>

using namespace Qt::StringLiterals;
using PackageKit::Daemon;
using PackageKit::Transaction;

Q_LOGGING_CATEGORY(lcApt, "nexus.store.apt")

namespace
{

Outcome::Error errorFor(Transaction::Error error)
{
    switch (error) {
    case Transaction::ErrorNotAuthorized:
        return Outcome::Error::NotAuthorized;
    case Transaction::ErrorNoNetwork:
    case Transaction::ErrorPackageDownloadFailed:
    case Transaction::ErrorNoMoreMirrorsToTry:
    case Transaction::ErrorCannotFetchSources:
        return Outcome::Error::NoNetwork;
    case Transaction::ErrorNoSpaceOnDevice:
        return Outcome::Error::NoSpace;
    case Transaction::ErrorCannotGetLock:
    case Transaction::ErrorLockRequired:
    case Transaction::ErrorCancelledPriority:
        return Outcome::Error::Busy;
    case Transaction::ErrorPackageNotFound:
    case Transaction::ErrorPackageNotInstalled:
    case Transaction::ErrorUpdateNotFound:
        return Outcome::Error::NotFound;
    case Transaction::ErrorCannotRemoveSystemPackage:
        return Outcome::Error::Essential;
    case Transaction::ErrorTransactionCancelled:
        return Outcome::Error::Cancelled;
    default:
        return Outcome::Error::Failed;
    }
}

bool goesAway(Transaction::Info info)
{
    return info == Transaction::InfoRemoving || info == Transaction::InfoRemove ||
           info == Transaction::InfoObsoleting || info == Transaction::InfoObsolete;
}

QString stageText(Transaction::Status status)
{
    switch (status) {
    case Transaction::StatusWait:
    case Transaction::StatusWaitingForLock:
        return AptSource::tr("Waiting for another program");
    case Transaction::StatusWaitingForAuth:
        return AptSource::tr("Waiting for permission");
    case Transaction::StatusDownload:
        return AptSource::tr("Downloading");
    case Transaction::StatusInstall:
    case Transaction::StatusCommit:
    case Transaction::StatusUpdate:
        return AptSource::tr("Installing");
    case Transaction::StatusRemove:
        return AptSource::tr("Removing");
    case Transaction::StatusRefreshCache:
    case Transaction::StatusDownloadRepository:
    case Transaction::StatusDownloadPackagelist:
    case Transaction::StatusLoadingCache:
        return AptSource::tr("Refreshing the catalogue");
    case Transaction::StatusCleanup:
    case Transaction::StatusFinished:
        return AptSource::tr("Finishing");
    default:
        return AptSource::tr("Preparing");
    }
}

} // namespace

AptSource::AptSource(QObject *parent)
    : SourceBackend(parent)
{
    // Interactive: polkit may ask for a password.
    Daemon::setHints(
        QStringList{u"interactive=true"_s, u"background=false"_s, "locale="_L1 + QLocale().name() + ".UTF-8"_L1});
    m_rereadTimer.setSingleShot(true);
    m_rereadTimer.setInterval(std::chrono::milliseconds(300));
    connect(&m_rereadTimer, &QTimer::timeout, this, &AptSource::readInstalled);
    // Sent after every change, whichever program made it.
    connect(Daemon::global(), &Daemon::updatesChanged, &m_rereadTimer, qOverload<>(&QTimer::start));
    connect(Daemon::global(), &Daemon::isRunningChanged, &m_rereadTimer, [this] {
        if (m_state == Unavailable && Daemon::isRunning()) {
            m_rereadTimer.start();
        }
    });
    readInstalled();
}

void AptSource::run(Transaction *transaction, int job, const Done &done)
{
    const auto report = std::make_shared<Report>();
    if (job != 0) {
        m_jobs[job].transaction = transaction;
        const auto update = [this, job, transaction] {
            if (m_jobs.value(job).transaction == transaction) {
                showProgress(job);
            }
        };
        connect(transaction, &Transaction::percentageChanged, this, update);
        connect(transaction, &Transaction::statusChanged, this, update);
        connect(transaction, &Transaction::allowCancelChanged, this, update);
    }
    connect(transaction, &Transaction::package, this,
            [report](Transaction::Info info, const QString &id, const QString & /*summary*/) {
                report->packages.append({.info = info, .id = id, .name = Transaction::packageName(id)});
            });
    connect(transaction, &Transaction::details, this, [report](const PackageKit::Details &details) {
        // Absent in versions of PackageKit before 1.2.7.
        const quint64 download = details.value(u"download-size"_s).toULongLong();
        report->sizes.insert(details.packageId(), {.installed = details.size(), .download = download});
    });
    connect(transaction, &Transaction::errorCode, this, [report](Transaction::Error error, const QString &details) {
        qCDebug(lcApt) << "PackageKit reported" << error << details;
        // A transaction without a daemon first reports the real problem and
        // then that it has no ID.
        if (report->outcome.error == Outcome::Error::None) {
            report->outcome = {.error = errorFor(error), .details = details, .packages = {}};
        }
    });
    // Queued: the transaction still uses itself after this signal.
    connect(
        transaction, &Transaction::finished, this,
        [report, done](Transaction::Exit exit, uint /*runtime*/) {
            if (exit == Transaction::ExitCancelled) {
                report->outcome = {.error = Outcome::Error::Cancelled, .details = {}, .packages = {}};
            } else if (exit != Transaction::ExitSuccess && report->outcome.error == Outcome::Error::None) {
                report->outcome.error = Outcome::Error::Failed;
            }
            done(*report);
        },
        Qt::QueuedConnection);
}

void AptSource::readInstalled()
{
    if (m_reading) {
        m_rereadTimer.start();
        return;
    }
    m_reading = true;
    run(Daemon::getPackages(Transaction::FilterInstalled), 0, [this](const Report &report) {
        m_reading = false;
        const State state = report.outcome.error == Outcome::Error::None ? Ready : Unavailable;
        if (state == Ready) {
            m_installed.clear();
            for (const Package &package : report.packages) {
                InstalledApplication application;
                application.version = Transaction::packageVersion(package.id);
                m_installed.insert(package.name, application);
            }
        } else {
            qCWarning(lcApt) << "The installed packages could not be read:" << report.outcome.details;
        }
        if (state != m_state) {
            m_state = state;
            Q_EMIT stateChanged();
        }
        Q_EMIT installedChanged();
    });
}

void AptSource::findPackage(const QString &name, Transaction::Filter version, int job,
                            const std::function<void(const Package &package, const Report &)> &found)
{
    run(Daemon::resolve(name, Transaction::FilterArch | version), job, [name, found](const Report &report) {
        Package match;
        for (const Package &package : report.packages) {
            // The installed one wins, so a removal names what is there.
            if (package.name == name && (match.id.isEmpty() || package.installed())) {
                match = package;
            }
        }
        found(match, report);
    });
}

QFuture<OfferDetails> AptSource::details(const Entry &entry)
{
    const Offer *offer = entry.offer(UbuntuSourceId);
    if (offer == nullptr || m_state == Unavailable) {
        return QtFuture::makeReadyValueFuture(OfferDetails());
    }
    auto promise = std::make_shared<QPromise<OfferDetails>>();
    promise->start();
    const auto answer = [promise](const OfferDetails &details) {
        promise->addResult(details);
        promise->finish();
    };
    findPackage(offer->handle, Transaction::FilterNewest, 0,
                [this, answer](const Package &package, const Report & /*report*/) {
                    if (package.id.isEmpty()) {
                        answer({});
                        return;
                    }
                    run(Daemon::getDetails(package.id), 0, [id = package.id, answer](const Report &report) {
                        OfferDetails details;
                        details.texts.version = Transaction::packageVersion(id);
                        const Sizes sizes = report.sizes.value(id);
                        details.installedBytes = sizes.installed;
                        details.downloadBytes = sizes.download;
                        answer(details);
                    });
                });
    return promise->future();
}

QFuture<QList<Entry>> AptSource::search(const QString & /*text*/)
{
    // Every application of the archive is in the AppStream catalogue.
    return QtFuture::makeReadyValueFuture(QList<Entry>());
}

void AptSource::simulateRemoval(const QString &package, int job,
                                const std::function<void(const QString &id, const RemovalPlan &)> &done)
{
    // Not the newest: with an update waiting, that one is not installed.
    findPackage(
        package, Transaction::FilterInstalled, job,
        [this, package, job, done](const Package &match, const Report &found) {
            const QString id = match.id;
            RemovalPlan plan;
            if (id.isEmpty() || !match.installed()) {
                plan.outcome = found.outcome;
                if (plan.outcome.error == Outcome::Error::None) {
                    plan.outcome.error = Outcome::Error::NotFound;
                }
                done(id, plan);
                return;
            }
            Transaction *transaction = Daemon::removePackage(
                id, true, false, Transaction::TransactionFlagSimulate | Transaction::TransactionFlagOnlyTrusted);
            run(transaction, job, [package, id, done](const Report &report) {
                RemovalPlan effects;
                effects.outcome = report.outcome;
                for (const Package &other : report.packages) {
                    if (goesAway(other.info) && other.name != package && !effects.packages.contains(other.name)) {
                        effects.packages.append(other.name);
                    }
                }
                effects.packages.sort();
                effects.essential = essentialPackages(QStringList(package) + effects.packages);
                if (effects.outcome.error == Outcome::Error::Essential) {
                    // apt's own list, of which it reports no packages.
                    effects.outcome = {};
                    if (effects.essential.isEmpty()) {
                        effects.essential.append(package);
                    }
                }
                done(id, effects);
            });
        });
}

QFuture<RemovalPlan> AptSource::planRemoval(const Entry &entry)
{
    const Offer *offer = entry.offer(UbuntuSourceId);
    RemovalPlan unavailable;
    unavailable.outcome.error = Outcome::Error::NotAvailable;
    if (offer == nullptr || m_state != Ready) {
        return QtFuture::makeReadyValueFuture(unavailable);
    }
    auto promise = std::make_shared<QPromise<RemovalPlan>>();
    promise->start();
    simulateRemoval(offer->handle, 0, [promise](const QString & /*id*/, const RemovalPlan &plan) {
        promise->addResult(plan);
        promise->finish();
    });
    return promise->future();
}

void AptSource::start(int job, const Operation &operation)
{
    m_jobs.insert(job, {});
    const Offer *offer = operation.entry.offer(UbuntuSourceId);
    const bool needsPackage = operation.kind == Operation::Kind::Install || operation.kind == Operation::Kind::Remove;
    if (operation.kind == Operation::Kind::AddFlathub || (needsPackage && offer == nullptr)) {
        finish(job, {.error = Outcome::Error::NotFound, .details = {}, .packages = {}});
        return;
    }
    if (m_state == Unavailable) {
        // This also asks PackageKit again, which may be there by now.
        finish(job, {.error = Outcome::Error::NotAvailable, .details = {}, .packages = {}});
        return;
    }
    Q_EMIT progress(job, -1, tr("Preparing"), true);
    if (operation.kind == Operation::Kind::Install) {
        install(job, operation.entry);
    } else if (operation.kind == Operation::Kind::Remove) {
        remove(job, operation);
    } else {
        m_jobs[job].showProgress = true;
        run(Daemon::refreshCache(true), job, [this, job](const Report &report) { finish(job, report.outcome); });
    }
}

void AptSource::install(int job, const Entry &entry)
{
    findPackage(entry.offer(UbuntuSourceId)->handle, Transaction::FilterNewest, job,
                [this, job](const Package &package, const Report &found) {
                    const QString id = package.id;
                    if (found.outcome.error != Outcome::Error::None || m_jobs.value(job).cancelled) {
                        finish(job, found.outcome);
                        return;
                    }
                    if (id.isEmpty()) {
                        finish(job, {.error = Outcome::Error::NotFound, .details = {}, .packages = {}});
                        return;
                    }
                    if (package.installed()) {
                        finish(job, {});
                        return;
                    }
                    // A conflict can make apt remove something to install something else.
                    Transaction *simulation = Daemon::installPackage(id, Transaction::TransactionFlagSimulate |
                                                                             Transaction::TransactionFlagOnlyTrusted);
                    run(simulation, job, [this, job, id](const Report &report) {
                        QStringList removed;
                        for (const Package &other : report.packages) {
                            if (goesAway(other.info)) {
                                removed.append(other.name);
                            }
                        }
                        if (report.outcome.error != Outcome::Error::None || m_jobs.value(job).cancelled) {
                            finish(job, report.outcome);
                        } else if (!removed.isEmpty()) {
                            finish(job, {.error = Outcome::Error::WouldRemove, .details = {}, .packages = removed});
                        } else {
                            m_jobs[job].showProgress = true;
                            run(Daemon::installPackage(id, Transaction::TransactionFlagOnlyTrusted), job,
                                [this, job](const Report &installed) { finish(job, installed.outcome); });
                        }
                    });
                });
}

void AptSource::remove(int job, const Operation &operation)
{
    // Checked again here, because other software may have changed since the
    // person agreed, and because this is the place that removes.
    simulateRemoval(
        operation.entry.offer(UbuntuSourceId)->handle, job,
        [this, job, confirmed = operation.confirmed](const QString &id, const RemovalPlan &plan) {
            QStringList unexpected;
            for (const QString &package : plan.packages) {
                if (!confirmed.contains(package)) {
                    unexpected.append(package);
                }
            }
            if (plan.outcome.error != Outcome::Error::None || m_jobs.value(job).cancelled) {
                finish(job, plan.outcome);
            } else if (!plan.essential.isEmpty()) {
                finish(job, {.error = Outcome::Error::Essential, .details = {}, .packages = plan.essential});
            } else if (!unexpected.isEmpty()) {
                finish(job, {.error = Outcome::Error::WouldRemove, .details = {}, .packages = unexpected});
            } else {
                m_jobs[job].showProgress = true;
                // PackageKit refuses if there are others after all.
                run(Daemon::removePackage(id, !plan.packages.isEmpty(), false, Transaction::TransactionFlagOnlyTrusted),
                    job, [this, job](const Report &removed) { finish(job, removed.outcome); });
            }
        });
}

void AptSource::cancel(int job)
{
    const auto running = m_jobs.find(job);
    if (running == m_jobs.end()) {
        return;
    }
    // Also stops between two transactions of the same job.
    running->cancelled = !running->showProgress;
    running->cancelRequested = true;
    if (running->transaction) {
        running->transaction->cancel();
    }
}

void AptSource::showProgress(int job)
{
    const Job running = m_jobs.value(job);
    if (!running.showProgress || running.transaction.isNull()) {
        return;
    }
    // The queue says "Cancelling" until the job ends or it is too late for that.
    if (running.cancelRequested && running.transaction->allowCancel()) {
        return;
    }
    constexpr uint unknown = 101;
    const uint percentage = running.transaction->percentage();
    Q_EMIT progress(job, percentage >= unknown ? -1 : percentage / 100.0, stageText(running.transaction->status()),
                    running.transaction->allowCancel());
}

void AptSource::finish(int job, const Outcome &outcome)
{
    const bool cancelled = m_jobs.value(job).cancelled;
    if (m_jobs.remove(job) == 0) {
        return;
    }
    m_rereadTimer.start();
    Outcome result = outcome;
    if (cancelled) {
        result = {.error = Outcome::Error::Cancelled, .details = {}, .packages = {}};
    }
    Q_EMIT finished(job, result);
}
