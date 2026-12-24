#include "dbusvalues.h"

#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusSignature>
#include <QDBusVariant>
#include <QHash>
#include <QJSEngine>

#include <cmath>
#include <limits>

namespace
{
// Demarshalling moves a position inside the argument, so each one is read once.
QVariant readArgument(const QDBusArgument &argument)
{
    switch (argument.currentType()) {
    case QDBusArgument::ArrayType: {
        QVariantList list;
        argument.beginArray();
        while (!argument.atEnd()) {
            list.append(readArgument(argument));
        }
        argument.endArray();
        return list;
    }
    case QDBusArgument::StructureType: {
        QVariantList list;
        argument.beginStructure();
        while (!argument.atEnd()) {
            list.append(readArgument(argument));
        }
        argument.endStructure();
        return list;
    }
    case QDBusArgument::MapType: {
        QVariantMap map;
        argument.beginMap();
        while (!argument.atEnd()) {
            argument.beginMapEntry();
            const QString key = readArgument(argument).toString();
            map.insert(key, readArgument(argument));
            argument.endMapEntry();
        }
        argument.endMap();
        return map;
    }
    default:
        return DBusValues::toPlain(argument.asVariant());
    }
}

// JavaScript numbers are doubles: whole numbers are exact up to 2^53.
constexpr double largestExactInteger = 9007199254740992.0;

std::optional<double> toNumber(const QVariant &value)
{
    switch (value.typeId()) {
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double: {
        const double number = value.toDouble();
        return std::isfinite(number) ? std::optional(number) : std::nullopt;
    }
    default:
        return std::nullopt;
    }
}

template <typename Integer>
std::optional<QVariant> toInteger(const QVariant &value)
{
    const std::optional<double> number = toNumber(value);
    const double lowest = std::max(static_cast<double>(std::numeric_limits<Integer>::lowest()), -largestExactInteger);
    const double highest = std::min(static_cast<double>(std::numeric_limits<Integer>::max()), largestExactInteger);
    if (!number || std::trunc(*number) != *number || *number < lowest || *number > highest) {
        return std::nullopt;
    }
    return QVariant::fromValue(static_cast<Integer>(*number));
}

std::optional<QVariant> toStringList(const QVariant &value)
{
    if (value.typeId() == QMetaType::QStringList) {
        return value;
    }
    if (value.typeId() != QMetaType::QVariantList) {
        return std::nullopt;
    }
    QStringList strings;
    const QVariantList items = value.toList();
    for (const QVariant &item : items) {
        if (item.typeId() != QMetaType::QString) {
            return std::nullopt;
        }
        strings.append(item.toString());
    }
    return strings;
}
} // namespace

QVariant DBusValues::toPlain(const QVariant &value)
{
    const QMetaType type = value.metaType();
    if (type == QMetaType::fromType<QDBusArgument>()) {
        return readArgument(value.value<QDBusArgument>());
    }
    if (type == QMetaType::fromType<QDBusVariant>()) {
        return toPlain(value.value<QDBusVariant>().variant());
    }
    if (type == QMetaType::fromType<QDBusObjectPath>()) {
        return value.value<QDBusObjectPath>().path();
    }
    if (type == QMetaType::fromType<QDBusSignature>()) {
        return value.value<QDBusSignature>().signature();
    }
    switch (value.typeId()) {
    case QMetaType::UChar:
    case QMetaType::Short:
    case QMetaType::UShort:
        return value.toInt();
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        return value.toDouble();
    case QMetaType::QByteArray: {
        QVariantList bytes;
        const QByteArray data = value.toByteArray();
        for (const char byte : data) {
            bytes.append(static_cast<int>(static_cast<unsigned char>(byte)));
        }
        return bytes;
    }
    case QMetaType::QStringList: {
        QVariantList strings;
        const QStringList items = value.toStringList();
        for (const QString &item : items) {
            strings.append(item);
        }
        return strings;
    }
    case QMetaType::QVariantList: {
        QVariantList list;
        const QVariantList items = value.toList();
        for (const QVariant &item : items) {
            list.append(toPlain(item));
        }
        return list;
    }
    case QMetaType::QVariantMap: {
        QVariantMap map = value.toMap();
        for (QVariant &item : map) {
            item = toPlain(item);
        }
        return map;
    }
    default:
        return value;
    }
}

QJSValue DBusValues::toScript(QJSEngine &engine, const QVariant &plain)
{
    if (plain.typeId() == QMetaType::QVariantList) {
        const QVariantList list = plain.toList();
        QJSValue array = engine.newArray(static_cast<uint>(list.size()));
        for (qsizetype i = 0; i < list.size(); ++i) {
            array.setProperty(static_cast<quint32>(i), toScript(engine, list.at(i)));
        }
        return array;
    }
    if (plain.typeId() == QMetaType::QVariantMap) {
        const QVariantMap map = plain.toMap();
        QJSValue object = engine.newObject();
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            object.setProperty(it.key(), toScript(engine, it.value()));
        }
        return object;
    }
    return engine.toScriptValue(plain);
}

QVariant DBusValues::defaultFor(const QString &type)
{
    if (type.startsWith(u"a{")) {
        return QVariantMap();
    }
    if (type.startsWith(u'a') || type.startsWith(u'(')) {
        return QVariantList();
    }
    if (type == u"b") {
        return false;
    }
    if (type == u"s" || type == u"o" || type == u"g") {
        return QString();
    }
    return 0;
}

std::optional<QVariant> DBusValues::toDBus(const QVariant &value, const QString &type)
{
    if (type == u"as") {
        return toStringList(value);
    }
    switch (type.size() == 1 ? type.front().toLatin1() : '\0') {
    case 'b':
        return value.typeId() == QMetaType::Bool ? std::optional(value) : std::nullopt;
    case 's':
        return value.typeId() == QMetaType::QString ? std::optional(value) : std::nullopt;
    case 'd': {
        const std::optional<double> number = toNumber(value);
        return number ? std::optional(QVariant(*number)) : std::nullopt;
    }
    case 'y':
        return toInteger<uchar>(value);
    case 'n':
        return toInteger<short>(value);
    case 'q':
        return toInteger<ushort>(value);
    case 'i':
        return toInteger<int>(value);
    case 'u':
        return toInteger<uint>(value);
    case 'x':
        return toInteger<qlonglong>(value);
    case 't':
        return toInteger<qulonglong>(value);
    default:
        return std::nullopt;
    }
}

QString DBusValues::shortErrorName(const QString &name)
{
    const QString contractPrefix = QStringLiteral("io.github.davidgelmann.Nexus1.Error.");
    if (name.startsWith(contractPrefix)) {
        return name.sliced(contractPrefix.size());
    }
    // The same choice as nexus_core::Error::from_service.
    static const QHash<QString, QString> busErrors = {
        {QStringLiteral("AccessDenied"), QStringLiteral("NotAuthorized")},
        {QStringLiteral("AuthFailed"), QStringLiteral("NotAuthorized")},
        {QStringLiteral("InteractiveAuthorizationRequired"), QStringLiteral("NotAuthorized")},
        {QStringLiteral("InvalidArgs"), QStringLiteral("InvalidArgument")},
        {QStringLiteral("Disconnected"), QStringLiteral("NotAvailable")},
        {QStringLiteral("NameHasNoOwner"), QStringLiteral("NotAvailable")},
        {QStringLiteral("NoReply"), QStringLiteral("NotAvailable")},
        {QStringLiteral("NoServer"), QStringLiteral("NotAvailable")},
        {QStringLiteral("ServiceUnknown"), QStringLiteral("NotAvailable")},
        {QStringLiteral("UnknownObject"), QStringLiteral("NotFound")},
    };
    const QString busPrefix = QStringLiteral("org.freedesktop.DBus.Error.");
    if (name.startsWith(busPrefix)) {
        const QString shortName = name.sliced(busPrefix.size());
        // The program could not be started.
        if (shortName.startsWith(u"Spawn.")) {
            return QStringLiteral("NotAvailable");
        }
        return busErrors.value(shortName, QStringLiteral("Failed"));
    }
    return QStringLiteral("Failed");
}
