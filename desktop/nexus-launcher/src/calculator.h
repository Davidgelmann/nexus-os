#pragma once

#include <QString>

#include <optional>

namespace nexus
{

/// Works out plain arithmetic: + - * / ^ %, brackets and decimals. Returns
/// nothing for text that is not a complete calculation, for a lone number, and
/// for results that are not finite. Nothing is ever run as code.
///
/// `decimalPoint` is the user's. A dot is always accepted as well.
[[nodiscard]] std::optional<double> calculate(QStringView expression, QChar decimalPoint = u'.');

/// The value as text without rounding noise, ready to paste.
[[nodiscard]] QString formatNumber(double value, QChar decimalPoint = u'.');

} // namespace nexus
