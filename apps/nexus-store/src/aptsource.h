#pragma once

#include "sourcebackend.h"

#include <Transaction>

#include <QHash>
#include <QPointer>
#include <QTimer>

#include <functional>

/// Ubuntu packages through PackageKit, as the user. PackageKit asks polkit for
/// permission, so no part of the store runs as root.
class AptSource : public SourceBackend
{
    Q_OBJECT

public:
    explicit AptSource(QObject *parent = nullptr);

    [[nodiscard]] QString id() const override { return UbuntuSourceId; }
    [[nodiscard]] State state() const override { return m_state; }
    [[nodiscard]] QHash<QString, InstalledApplication> installed() const override { return m_installed; }
    [[nodiscard]] QFuture<OfferDetails> details(const Entry &entry) override;
    [[nodiscard]] QFuture<QList<Entry>> search(const QString &text) override;
    [[nodiscard]] QFuture<RemovalPlan> planRemoval(const Entry &entry) override;
    void start(int job, const Operation &operation) override;
    void cancel(int job) override;

private:
    struct Package {
        PackageKit::Transaction::Info info = PackageKit::Transaction::InfoUnknown;
        QString id;
        QString name;

        /// The last part of the ID cannot tell: apt's is "manual:..." or
        /// "auto:..." for installed packages, others have "installed".
        [[nodiscard]] bool installed() const { return info == PackageKit::Transaction::InfoInstalled; }
    };
    struct Sizes {
        quint64 installed = 0;
        quint64 download = 0;
    };
    /// Everything that a transaction reported.
    struct Report {
        Outcome outcome;
        QList<Package> packages;
        /// By package ID.
        QHash<QString, Sizes> sizes;
    };
    struct Job {
        QPointer<PackageKit::Transaction> transaction;
        /// Asked for before the real change began, so there will be none.
        bool cancelled = false;
        /// Asked for at any time.
        bool cancelRequested = false;
        /// Progress of the simulation says nothing about the real work.
        bool showProgress = false;
    };
    using Done = std::function<void(const Report &report)>;

    /// Collects what `transaction` reports. `job` is 0 for questions.
    void run(PackageKit::Transaction *transaction, int job, const Done &done);
    void readInstalled();
    void findPackage(const QString &name, PackageKit::Transaction::Filter version, int job,
                     const std::function<void(const Package &package, const Report &)> &found);
    void simulateRemoval(const QString &package, int job,
                         const std::function<void(const QString &id, const RemovalPlan &)> &done);
    void install(int job, const Entry &entry);
    void remove(int job, const Operation &operation);
    void showProgress(int job);
    void finish(int job, const Outcome &outcome);

    State m_state = Checking;
    QHash<QString, InstalledApplication> m_installed;
    QHash<int, Job> m_jobs;
    /// Several changes in a row lead to one new list of installed packages.
    QTimer m_rereadTimer;
    bool m_reading = false;
};
