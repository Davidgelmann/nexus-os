#include "mockservices.h"

#include <QDBusMetaType>

#include <utility>

using namespace Qt::StringLiterals;

using Dictionaries = QList<QVariantMap>;

namespace
{

QVariant typed(const QVariant &value)
{
    if (value.typeId() != QMetaType::QVariantList) {
        return value;
    }
    Dictionaries list;
    const QVariantList items = value.toList();
    for (const QVariant &item : items) {
        list.append(item.toMap());
    }
    return QVariant::fromValue(list);
}

} // namespace

MockService::MockService(QDBusConnection bus, const QString &interface, QString methods)
    : m_bus(std::move(bus))
    , m_interface(interface)
    , m_path(u'/' + QString(interface).replace(u'.', u'/'))
    , m_methods(std::move(methods))
    , m_thread(std::make_unique<QThread>())
{
    qDBusRegisterMetaType<Dictionaries>();
    m_thread->start();
    moveToThread(m_thread.get());
    run([this] { m_bus.registerVirtualObject(m_path, this); });
}

MockService::~MockService()
{
    QThread *home = QThread::currentThread();
    run([this, home] {
        m_bus.unregisterObject(m_path);
        moveToThread(home);
    });
    m_thread->quit();
    m_thread->wait();
}

void MockService::run(const std::function<void()> &action) const
{
    if (QThread::currentThread() == thread()) {
        action();
    } else {
        QMetaObject::invokeMethod(const_cast<MockService *>(this), action, Qt::BlockingQueuedConnection);
    }
}

QStringList MockService::calls() const
{
    QStringList result;
    run([&] { result = m_calls; });
    return result;
}

void MockService::beforeReply(const QString &method, const std::function<void()> &action)
{
    run([&] { m_before.insert(method, action); });
}

void MockService::hold(const QString &method)
{
    run([&] { m_held.insert(method, {}); });
}

void MockService::release(const QString &method)
{
    run([&] { m_bus.send(replyTo(m_held.take(method))); });
}

void MockService::set(const QString &property, const QVariant &value)
{
    run([&] {
        m_properties.insert(property, typed(value));
        QDBusMessage message =
            QDBusMessage::createSignal(m_path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
        message << m_interface << QVariantMap{{property, typed(value)}} << QStringList();
        m_bus.send(message);
    });
}

void MockService::sendSignal(const QString &name, const QVariantList &arguments)
{
    QDBusMessage message = QDBusMessage::createSignal(m_path, m_interface, name);
    message.setArguments(arguments);
    run([&] { m_bus.send(message); });
}

void MockService::progress(const QString &job, double fraction, const QString &stage)
{
    sendSignal(u"JobProgress"_s, {job, fraction, stage});
}

void MockService::finish(const QString &job, bool success, const QString &error, const QString &message)
{
    sendSignal(
        u"JobFinished"_s,
        {job, success, error.isEmpty() ? QString() : u"io.github.davidgelmann.Nexus1.Error."_s + error, message});
}

void MockService::answer(const QString &method, const QVariant &result)
{
    run([&] {
        m_errors.remove(method);
        m_answers.insert(method, result);
    });
}

void MockService::refuse(const QString &method, const QString &error, const QString &message)
{
    run([&] { m_errors.insert(method, {u"io.github.davidgelmann.Nexus1.Error."_s + error, message}); });
}

QString MockService::introspect(const QString & /*path*/) const
{
    return "<interface name=\""_L1 + m_interface + "\">"_L1 + m_methods + "</interface>"_L1;
}

QDBusMessage MockService::replyTo(const QDBusMessage &message) const
{
    const QString method = message.member();
    if (const auto error = m_errors.constFind(method); error != m_errors.cend()) {
        return message.createErrorReply(error->first, error->second);
    }
    return m_answers.contains(method) ? message.createReply(m_answers.value(method)) : message.createReply();
}

bool MockService::handleMessage(const QDBusMessage &message, const QDBusConnection &connection)
{
    if (message.member() == "GetAll"_L1) {
        return connection.send(message.createReply(QVariant(m_properties)));
    }
    if (message.interface() != m_interface) {
        return false;
    }
    m_calls.append(message.member());
    if (const auto action = m_before.value(message.member())) {
        action();
    }
    if (const auto held = m_held.find(message.member()); held != m_held.end()) {
        *held = message;
        return true;
    }
    return connection.send(replyTo(message));
}
