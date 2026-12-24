#include "servicevalues.h"

#include "dbusvalues.h"

#include <QMetaProperty>
#include <QQmlEngine>
#include <QtQml/qqmlinfo.h>

ServiceValues::ServiceValues(QObject *parent)
    : QQmlPropertyMap(this, parent)
{
}

void ServiceValues::update(const QString &name, const QVariant &plain)
{
    if (const auto known = m_plain.constFind(name); known != m_plain.cend() && *known == plain) {
        return;
    }
    m_plain.insert(name, plain);
    const bool compound = plain.typeId() == QMetaType::QVariantList || plain.typeId() == QMetaType::QVariantMap;
    QJSEngine *engine = compound ? qjsEngine(parent()) : nullptr;
    insert(name, engine ? QVariant::fromValue(DBusValues::toScript(*engine, plain)) : plain);
}

void ServiceValues::announce(const QString &name)
{
    const int index = metaObject()->indexOfProperty(name.toUtf8().constData());
    if (index >= 0) {
        // The signal exists only at run time, so it has no function to call.
        QMetaObject::activate(this, metaObject()->property(index).notifySignalIndex(), nullptr);
    }
}

QVariant ServiceValues::updateValue(const QString &key, const QVariant & /*input*/)
{
    qmlWarning(parent()) << "values." << key << " is read-only. Use set(\"" << key << "\", value).";
    return value(key);
}
