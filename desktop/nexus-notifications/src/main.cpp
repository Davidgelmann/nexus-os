#include "shellcomponent.h"

int main(int argc, char *argv[])
{
    return nexus::runShellComponent(argc, argv,
                                    {.name = QStringLiteral("Notifications"),
                                     .description = QStringLiteral("Notification service, popups and history"),
                                     .startsHidden = true});
}
