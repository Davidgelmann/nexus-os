#pragma once

#include <QVariant>

namespace nexus
{

/// Turns a value received over D-Bus into plain Qt types that QML understands.
/// Structures and arrays become lists, dictionaries become maps, byte arrays
/// become QByteArray and object paths become strings.
[[nodiscard]] QVariant fromDBus(const QVariant &value);

} // namespace nexus
