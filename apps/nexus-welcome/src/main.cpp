#include <application.h>

int main(int argc, char *argv[])
{
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("Welcome"),
                                  .description = QStringLiteral("Get to know NEXUS OS"),
                                  .argumentSyntax = QStringLiteral(""),
                                  .singleInstance = true});
}
