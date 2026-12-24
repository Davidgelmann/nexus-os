#pragma once

#include "sourcebackend.h"

/// A source that does exactly what a test says.
class FakeSource : public SourceBackend
{
    Q_OBJECT

public:
    FakeSource(QString id, State state)
        : m_id(std::move(id))
        , m_state(state)
    {
    }

    [[nodiscard]] QString id() const override { return m_id; }
    [[nodiscard]] State state() const override { return m_state; }
    [[nodiscard]] QHash<QString, InstalledApplication> installed() const override { return m_installed; }
    [[nodiscard]] QFuture<OfferDetails> details(const Entry & /*entry*/) override
    {
        return QtFuture::makeReadyValueFuture(offerDetails);
    }
    [[nodiscard]] QFuture<QList<Entry>> search(const QString & /*text*/) override
    {
        return QtFuture::makeReadyValueFuture(found);
    }
    [[nodiscard]] QFuture<RemovalPlan> planRemoval(const Entry & /*entry*/) override
    {
        return QtFuture::makeReadyValueFuture(plan);
    }
    void start(int job, const Operation &operation) override { started.append({job, operation}); }
    void cancel(int job) override { cancelled.append(job); }

    void setState(State state)
    {
        m_state = state;
        Q_EMIT stateChanged();
    }
    void setInstalled(const QHash<QString, InstalledApplication> &installed)
    {
        m_installed = installed;
        Q_EMIT installedChanged();
    }

    OfferDetails offerDetails;
    QList<Entry> found;
    RemovalPlan plan;
    QList<std::pair<int, Operation>> started;
    QList<int> cancelled;

private:
    QString m_id;
    State m_state;
    QHash<QString, InstalledApplication> m_installed;
};
