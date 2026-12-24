#pragma once

#include <QString>

class KJob;

/// Plain sentences for the errors people meet most: what happened and what to
/// do about it. Other errors keep KDE's own text.
namespace kioerrors
{

[[nodiscard]] QString text(const KJob &job);

} // namespace kioerrors
