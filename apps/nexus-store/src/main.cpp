#include <application.h>

int main(int argc, char *argv[])
{
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("Store"),
                                  .description = QStringLiteral("Find and install applications"),
                                  .argumentSyntax = QStringLiteral("[application]"),
                                  .singleInstance = true});
}
