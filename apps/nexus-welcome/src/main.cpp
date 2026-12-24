#include "firstrun.h"

#include <application.h>

#include <cstdlib>

int main(int argc, char *argv[])
{
    // The autostart entry passes --first-run. Decide before anything is loaded,
    // so that a login costs next to nothing once the user is done.
    if (FirstRun::takeOption(argc, argv) && !FirstRun().shouldOpen()) {
        return EXIT_SUCCESS;
    }
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("Welcome"),
                                  .description = QStringLiteral("Get to know NEXUS OS"),
                                  .argumentSyntax = QStringLiteral(""),
                                  .singleInstance = true});
}
