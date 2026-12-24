#include <application.h>

int main(int argc, char *argv[])
{
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("Settings"),
                                  .description = QStringLiteral("Change how this computer looks and works"),
                                  .argumentSyntax = QStringLiteral(""),
                                  .singleInstance = true});
}
