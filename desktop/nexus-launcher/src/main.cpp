#include "shellcomponent.h"

int main(int argc, char *argv[])
{
    return nexus::runShellComponent(argc, argv,
                                    {.name = QStringLiteral("Launcher"),
                                     .description = QStringLiteral("Application launcher and search"),
                                     .startsHidden = true});
}
