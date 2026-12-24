#pragma once

#include <QString>

/// Whether the system runs from the installation medium. Casper, which starts
/// Ubuntu's live images, leaves a folder in /run and an entry on the kernel's
/// command line.
[[nodiscard]] bool isLiveSession(const QString &casperFolder = QStringLiteral("/run/casper"),
                                 const QString &commandLineFile = QStringLiteral("/proc/cmdline"));
