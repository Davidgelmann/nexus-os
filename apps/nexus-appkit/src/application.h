#pragma once

#include <QString>

namespace nexus
{

struct ApplicationInfo {
    /// Name used for the QML module `Nexus.NAME`, the desktop file and the
    /// D-Bus name, for example "Files".
    QString name;
    /// One line for --help.
    QString description;
    /// Shown in --help for the arguments after the options, for example
    /// "[folder]". Empty: the program takes none.
    QString argumentSyntax;
    /// A second start opens the window that already exists.
    bool singleInstance = true;
};

/// The main function of every application. Loads `Main` from the QML module and
/// runs until the last window closes. Returns the exit code.
///
/// The QML side reads `--page` and the arguments from LaunchRequest. With
/// --check-startup the program quits after the first frame. Tests use that.
int runApplication(int argc, char *argv[], const ApplicationInfo &info);

/// Uses the Breeze icons where no desktop chose a theme, which is the case in
/// tests and outside Plasma.
void ensureIconTheme();

} // namespace nexus
