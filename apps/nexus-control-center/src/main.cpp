#include <application.h>

int main(int argc, char *argv[])
{
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("ControlCenter"),
                                  .description = QStringLiteral("See the state of this computer and look after it"),
                                  .argumentSyntax = QStringLiteral(""),
                                  .singleInstance = true});
}
