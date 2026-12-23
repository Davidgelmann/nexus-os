#include <application.h>

int main(int argc, char *argv[])
{
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("Files"),
                                  .description = QStringLiteral("Browse and organise your files"),
                                  .argumentSyntax = QStringLiteral("[folder]"),
                                  .singleInstance = false});
}
