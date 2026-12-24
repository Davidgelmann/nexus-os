#include <application.h>

int main(int argc, char *argv[])
{
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("UpdateCenter"),
                                  .description = QStringLiteral("Keep this computer up to date"),
                                  .argumentSyntax = QStringLiteral(""),
                                  .singleInstance = true});
}
