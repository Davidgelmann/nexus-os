#include "application.h"

#include "iconprovider.h"
#include "launchrequest.h"

#include <KDBusService>

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{

void addOptions(QCommandLineParser &parser, const nexus::ApplicationInfo &info)
{
    parser.setApplicationDescription(info.description);
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({u"page"_s, u"Open this page."_s, u"name"_s});
    parser.addOption(
        {u"check-startup"_s, u"Exit after the first frame is shown, or fail after 10 seconds. Used by tests."_s});
    if (!info.argumentSyntax.isEmpty()) {
        parser.addPositionalArgument(u"arguments"_s, u"What to open."_s, info.argumentSyntax);
    }
}

int checkStartup(const QString &program, QQuickWindow *window)
{
    bool frameShown = false;
    QObject::connect(
        window, &QQuickWindow::frameSwapped, qGuiApp,
        [&frameShown] {
            frameShown = true;
            QCoreApplication::quit();
        },
        Qt::QueuedConnection);
    QTimer::singleShot(std::chrono::seconds(10), qGuiApp, &QCoreApplication::quit);
    QGuiApplication::exec();
    // Closing the window also ends the event loop, so only the frame counts.
    if (!frameShown) {
        std::fprintf(stderr, "%s showed no frame on platform %s\n", qPrintable(program),
                     qPrintable(QGuiApplication::platformName()));
        return EXIT_FAILURE;
    }
    std::printf("%s: first frame shown on platform %s\n", qPrintable(program),
                qPrintable(QGuiApplication::platformName()));
    return EXIT_SUCCESS;
}

} // namespace

void nexus::ensureIconTheme()
{
    if (!QIcon::themeName().isEmpty() && QIcon::themeName() != "hicolor"_L1) {
        return;
    }
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() +
                               QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, u"icons"_s,
                                                         QStandardPaths::LocateDirectory));
    QIcon::setThemeName(u"breeze"_s);
}

int nexus::runApplication(int argc, char *argv[], const ApplicationInfo &info)
{
    const QGuiApplication app(argc, argv);
    const QString program = "nexus-"_L1 + info.name.toLower();
    // KDBusService builds the D-Bus name from the domain and this name, and the
    // result has to match the desktop file.
    QGuiApplication::setOrganizationName(u"nexus-os"_s);
    QGuiApplication::setOrganizationDomain(u"davidgelmann.github.io"_s);
    QGuiApplication::setApplicationName("Nexus"_L1 + info.name);
    QGuiApplication::setApplicationVersion(QStringLiteral(NEXUS_VERSION));
    QGuiApplication::setDesktopFileName("io.github.davidgelmann.Nexus"_L1 + info.name);
    ensureIconTheme();

    QCommandLineParser parser;
    addOptions(parser, info);
    parser.process(app);
    const bool checking = parser.isSet(u"check-startup"_s);
    LaunchRequest &request = LaunchRequest::instance();
    request.set(parser.value(u"page"_s), parser.positionalArguments(), QDir::currentPath());

    std::unique_ptr<KDBusService> service;
    if (info.singleInstance && !checking) {
        // Ends this process when another one has the name, after telling it.
        service = std::make_unique<KDBusService>(KDBusService::Unique | KDBusService::NoExitOnFailure);
        QObject::connect(service.get(), &KDBusService::activateRequested, &request,
                         [&request, info](const QStringList &arguments, const QString &directory) {
                             QCommandLineParser again;
                             addOptions(again, info);
                             if (!arguments.isEmpty() && !again.parse(arguments)) {
                                 return;
                             }
                             request.set(again.value(u"page"_s), again.positionalArguments(), directory);
                             Q_EMIT request.activated();
                         });
    }

    QQmlApplicationEngine engine;
    engine.addImageProvider(QString::fromLatin1(IconProvider::Id), new IconProvider);
    engine.loadFromModule("Nexus."_L1 + info.name, u"Main"_s);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (window == nullptr) {
        std::fprintf(stderr, "%s could not load its interface\n", qPrintable(program));
        return EXIT_FAILURE;
    }
    if (checking) {
        return checkStartup(program, window);
    }
    return QGuiApplication::exec();
}
