#include "shellsettings.h"
#include "shortcutparking.h"
#include "themesync.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <cstdlib>

using namespace Qt::StringLiterals;

namespace
{

/// The file that exists from --enter until --leave has given everything back.
/// nexus-session-recover.service looks for it before a Plasma session starts.
bool createMarker(const QString &path)
{
    QFile file(path);
    if (QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly)) {
        return true;
    }
    qWarning("Cannot create %s, so the user's settings stay as they are.", qPrintable(path));
    return false;
}

} // namespace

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
    const QString marker = stateFolder + "/session-active"_L1;
    if (parser.isSet(leaveOption)) {
        const bool parked = shortcuts.leaveNexus();
        const bool restored = theme.restore() && parked;
        return restored && (!QFile::exists(marker) || QFile::remove(marker)) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    const ShellSettings settings;
    if (parser.isSet(enterOption)) {
        if (!createMarker(marker)) {
            return EXIT_FAILURE;
        }
        const bool parked = shortcuts.enterNexus();
        return theme.apply(settings.colorMode()) && parked ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    theme.apply(settings.colorMode());
    QObject::connect(&settings, &ShellSettings::appearanceChanged, &theme,
                     [&theme, &settings] { theme.apply(settings.colorMode()); });
    return QCoreApplication::exec();
}
