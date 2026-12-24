#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QStringList>
#include <QThread>
#include <QVariantMap>

#include <functional>
#include <memory>

/// One service object of the contract, with properties and answers that a test
/// sets. Lists of dictionaries go in as QVariantList of QVariantMap and out as
/// aa{sv}. It answers in a thread of its own and has to use its own connection,
/// so the window meets the same timing as with a real service.
class MockService : public QDBusVirtualObject
{
    Q_OBJECT

public:
    /// `methods` is the introspection data of the methods.
    MockService(QDBusConnection bus, const QString &interface, QString methods);
    ~MockService() override;

    void set(const QString &property, const QVariant &value);
    void sendSignal(const QString &name, const QVariantList &arguments);
    void progress(const QString &job, double fraction, const QString &stage);
    void finish(const QString &job, bool success = true, const QString &error = {}, const QString &message = {});
    /// The answer to a method. Without one, it returns nothing.
    void answer(const QString &method, const QVariant &result);
    void refuse(const QString &method, const QString &error, const QString &message = {});
    /// Runs before the reply, for signals that come first.
    void beforeReply(const QString &method, const std::function<void()> &action);
    /// Keeps the reply back until release().
    void hold(const QString &method);
    void release(const QString &method);
    [[nodiscard]] QStringList calls() const;

    [[nodiscard]] QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

private:
    /// Runs `action` in the service's thread and waits for it.
    void run(const std::function<void()> &action) const;
    [[nodiscard]] QDBusMessage replyTo(const QDBusMessage &message) const;

    QDBusConnection m_bus;
    QString m_interface;
    QString m_path;
    QString m_methods;
    QStringList m_calls;
    QVariantMap m_properties;
    QHash<QString, QVariant> m_answers;
    QHash<QString, std::pair<QString, QString>> m_errors;
    QHash<QString, std::function<void()>> m_before;
    QHash<QString, QDBusMessage> m_held;
    std::unique_ptr<QThread> m_thread;
};
