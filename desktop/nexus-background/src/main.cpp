#include "shellcomponent.h"

int main(int argc, char *argv[])
{
    return nexus::runShellComponent(argc, argv,
                                    {.name = QStringLiteral("Background"),
                                     .description = QStringLiteral("Desktop background"),
                                     .startsHidden = false});
}
