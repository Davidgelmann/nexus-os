#include "shellcomponent.h"

int main(int argc, char *argv[])
{
    return nexus::runShellComponent(argc, argv,
                                    {.name = QStringLiteral("Panel"),
                                     .description = QStringLiteral("Top panel of the NEXUS desktop"),
                                     .startsHidden = false});
}
