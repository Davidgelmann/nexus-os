#include "shellsettings.h"
#include "shortcutparking.h"
#include "themesync.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QStandardPaths>

#include <cstdlib>

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    const QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"nexus-session-sync"_s);
    QCoreApplication::setApplicationVersion(QStringLiteral(NEXUS_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        u"Gives Plasma applications the colours of the NEXUS colour mode until it is stopped."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption enterOption(u"enter"_s, u"Prepare the user's settings for a NEXUS session and exit."_s);
    const QCommandLineOption leaveOption(u"leave"_s, u"Undo that for a normal Plasma session and exit."_s);
    parser.addOption(enterOption);
    parser.addOption(leaveOption);
    parser.process(app);

    const QString stateFolder = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/nexus-os"_L1;
    const QString configFolder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const ShortcutParking shortcuts(configFolder + "/kglobalshortcutsrc"_L1, stateFolder + "/parked-shortcuts.conf"_L1);
    ThemeSync theme(QStandardPaths::findExecutable(u"plasma-apply-colorscheme"_s), stateFolder + "/session.conf"_L1);
    if (parser.isSet(leaveOption)) {
        const bool parked = shortcuts.leaveNexus();
        return theme.restore() && parked ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    const ShellSettings settings;
    if (parser.isSet(enterOption)) {
        const bool parked = shortcuts.enterNexus();
        return theme.apply(settings.colorMode()) && parked ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    theme.apply(settings.colorMode());
    QObject::connect(&settings, &ShellSettings::appearanceChanged, &theme,
                     [&theme, &settings] { theme.apply(settings.colorMode()); });
    return QCoreApplication::exec();
}
