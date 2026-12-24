#pragma once

#include <QStringList>

/// Packages that NEXUS OS needs to start, to show its desktop and to install
/// software. The store never removes them.
[[nodiscard]] bool isEssentialPackage(const QString &name);
[[nodiscard]] QStringList essentialPackages(const QStringList &names);
