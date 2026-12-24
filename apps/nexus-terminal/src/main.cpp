#include <application.h>

#include <array>
#include <string_view>

int main(int argc, char *argv[])
{
    // Other programs start a terminal emulator with "-e command arguments". The
    // options after it belong to that command.
    static std::array<char, 3> separator{'-', '-', '\0'};
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "-e") {
            argv[i] = separator.data();
        }
        if (argument == "-e" || argument == "--") {
            break;
        }
    }
    return nexus::runApplication(argc, argv,
                                 {.name = QStringLiteral("Terminal"),
                                  .description = QStringLiteral("Use the command line"),
                                  .argumentSyntax = QStringLiteral("[folder | -- command [arguments]]"),
                                  .singleInstance = false});
}
