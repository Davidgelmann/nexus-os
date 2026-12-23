#include <application.h>

int main(int argc, char *argv[])
{
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("Terminal"),
                                  .description = QStringLiteral("Use the command line"),
                                  .argumentSyntax = QStringLiteral(""),
                                  .singleInstance = false});
}
