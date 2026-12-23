#pragma once

#include <QString>

namespace nexus
{

struct ComponentInfo {
    /// Name used for the QML module `Nexus.NAME`, the D-Bus service and the
    /// desktop file, for example "Dock".
    QString name;
    /// One line for --help.
    QString description;
    /// True for components that show no window until someone asks for one.
    bool startsHidden = false;
};

/// The main function of every shell component. Loads `Main` from the QML
/// module and runs until the session ends. Returns the exit code.
///
/// With --check-startup it quits after the first frame, or once everything is
/// loaded for a component that starts hidden. Tests use that.
int runShellComponent(int argc, char *argv[], const ComponentInfo &info);

} // namespace nexus
