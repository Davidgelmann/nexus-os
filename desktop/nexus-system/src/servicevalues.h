#pragma once

#include <QQmlPropertyMap>
#include <QVariantMap>

/// The D-Bus properties of a service as QML sees them. Only NexusService
/// changes them; QML has to go through NexusService.set().
class ServiceValues : public QQmlPropertyMap
{
    Q_OBJECT

public:
    explicit ServiceValues(QObject *parent = nullptr);

    /// Stores a plain value. Bindings follow only if it is different.
    void update(const QString &name, const QVariant &plain);
    [[nodiscard]] QVariant plain(const QString &name) const { return m_plain.value(name); }

    /// Evaluates the bindings to this value again although it did not change.
    /// A switch that the person moved returns to the real state this way.
    void announce(const QString &name);

protected:
    QVariant updateValue(const QString &key, const QVariant &input) override;

private:
    // JavaScript objects cannot be compared, so the source of each is kept.
    QVariantMap m_plain;
};
