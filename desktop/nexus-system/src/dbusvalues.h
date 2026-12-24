#pragma once

#include <QJSValue>
#include <QString>
#include <QVariant>

#include <optional>

class QJSEngine;

/// Conversion between D-Bus values and the plain values that QML understands.
namespace DBusValues
{
/// Removes every D-Bus wrapper: numbers, strings, booleans, QVariantList and
/// QVariantMap are all that remains, at every depth.
[[nodiscard]] QVariant toPlain(const QVariant &value);

/// Turns a plain value into real JavaScript arrays and objects. Qt's own
/// conversion makes list wrappers, which Array.isArray() and concat() do not
/// treat as arrays.
[[nodiscard]] QJSValue toScript(QJSEngine &engine, const QVariant &plain);

/// The empty value for a D-Bus type: false, 0, "", [] or {}.
[[nodiscard]] QVariant defaultFor(const QString &type);

/// Converts a value from QML to exactly the D-Bus type. Empty if the value does
/// not fit: nothing is rounded, cut off or turned into text.
[[nodiscard]] std::optional<QVariant> toDBus(const QVariant &value, const QString &type);

/// The last part of a D-Bus error name if it is one of the contract. Errors of
/// the bus become the contract's nearest one, all others "Failed".
[[nodiscard]] QString shortErrorName(const QString &name);
} // namespace DBusValues
