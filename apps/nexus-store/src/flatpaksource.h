#pragma once

#include "sourcebackend.h"

#include <QHash>
#include <QJSValue>
#include <QQmlEngine>
#include <QVariantMap>

#include <functional>

/// Flatpak applications through the NEXUS Flatpak service. The connection
/// itself is made in FlatpakBridge.qml: this class says what to call and is
/// told what the service answered.
class FlatpakSource : public SourceBackend
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by Store")

    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    /// { name, title, url, enabled } objects.
    Q_PROPERTY(QVariantList remotes READ remotes NOTIFY remotesChanged)
    /// "missing", "disabled" or "enabled".
    Q_PROPERTY(QString flathub READ flathub NOTIFY remotesChanged)

public:
    using SourceBackend::SourceBackend;

    [[nodiscard]] QString id() const override { return FlatpakSourceId; }
    [[nodiscard]] State state() const override { return m_state; }
    [[nodiscard]] QHash<QString, InstalledApplication> installed() const override { return m_installed; }
    [[nodiscard]] QFuture<OfferDetails> details(const Entry &entry) override;
    [[nodiscard]] QFuture<QList<Entry>> search(const QString &text) override;
    [[nodiscard]] QFuture<RemovalPlan> planRemoval(const Entry &entry) override;
    void start(int job, const Operation &operation) override;
    void cancel(int job) override;

    [[nodiscard]] bool ready() const { return m_state == Ready; }
    [[nodiscard]] QVariantList remotes() const { return m_remotes; }
    [[nodiscard]] QString flathub() const;

    /// State of the service. `answered` is false until the first reply or
    /// while the service does not run.
    Q_INVOKABLE void setService(bool answered, const QVariantMap &values);
    /// Answer to callRequested. `error` is the last part of the error's name.
    Q_INVOKABLE void reply(int call, const QVariant &result, const QString &error, const QString &message);
    /// For NexusService.notified, which hands over a JavaScript array.
    Q_INVOKABLE void notified(const QString &name, const QJSValue &arguments);
    Q_INVOKABLE void receive(const QString &signal, const QVariantList &arguments);

Q_SIGNALS:
    void remotesChanged();
    void callRequested(int call, const QString &method, const QVariantList &arguments);

private:
    struct Job {
        Operation::Kind kind = Operation::Kind::Install;
        /// The service's name for the job, once it is known.
        QString remoteId;
        bool cancelled = false;
    };
    struct Signal {
        QString name;
        QVariantList arguments;
    };
    using Answer = std::function<void(const QVariant &result, const Outcome &outcome)>;

    void readInstalled(const QVariantList &installed);
    void call(const QString &method, const QVariantList &arguments, const Answer &answer);
    void startJob(int job, const QString &method, const QVariantList &arguments);
    void install(int job, const Entry &entry);
    void findDetails(const QStringList &ids, const Answer &answer);
    void finish(int job, const Outcome &outcome);
    void handle(int job, const Signal &signal);
    [[nodiscard]] int jobFor(const QString &remoteId) const;

    State m_state = Checking;
    QHash<QString, InstalledApplication> m_installed;
    /// `Installed` as the service gave it.
    QVariantList m_installedValues;
    /// Needed to remove an application.
    QHash<QString, QString> m_refs;
    QVariantList m_remotes;
    QHash<int, Answer> m_answers;
    int m_lastCall = 0;
    QHash<int, Job> m_jobs;
    /// Signals can overtake the reply that names their job. They are kept while
    /// such a reply is missing.
    int m_unnamedJobs = 0;
    QList<Signal> m_early;
};
