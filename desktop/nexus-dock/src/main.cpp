#include "shellcomponent.h"

int main(int argc, char *argv[])
{
    return nexus::runShellComponent(argc, argv,
                                    {.name = QStringLiteral("Dock"),
                                     .description = QStringLiteral("Dock with pinned and running applications"),
                                     .startsHidden = false});
}
