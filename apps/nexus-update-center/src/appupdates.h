#pragma once

#include "servicestate.h"

/// State of the Flatpak application updates, from the service Flatpak.
class AppUpdates : public ServiceState
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(AppUpdates::Phase phase READ phase NOTIFY changed)
    /// { ref, id, name, bytes }
    Q_PROPERTY(QVariantList updates READ updates NOTIFY updatesChanged)
    Q_PROPERTY(double totalBytes READ totalBytes NOTIFY updatesChanged)

public:
    enum Phase {
        Connecting,
        Unavailable,
        Refreshing,
        Updating,
        /// Another program installs or removes an application.
        Working,
        Failed,
        Available,
        UpToDate,
    };
    Q_ENUM(Phase)

    explicit AppUpdates(QObject *parent = nullptr)
        : ServiceState(QStringLiteral("Flatpak"), parent)
    {
    }

    [[nodiscard]] Phase phase() const;
    [[nodiscard]] QVariantList updates() const { return m_updates; }
    [[nodiscard]] double totalBytes() const { return m_totalBytes; }

    Q_INVOKABLE void refresh();
    /// An empty list updates everything.
    Q_INVOKABLE void update(const QStringList &refs);
    Q_INVOKABLE void retry();

Q_SIGNALS:
    void updatesChanged();

protected:
    [[nodiscard]] QString normalKind(const QString &kind) const override;
    void valuesUpdated() override;

private:
    QVariantList m_source;
    QVariantList m_updates;
    double m_totalBytes = 0;
    QStringList m_wanted;
};
