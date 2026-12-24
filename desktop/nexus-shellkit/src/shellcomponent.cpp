#include "shellcomponent.h"

#include "componentservice.h"
#include "iconprovider.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace Qt::StringLiterals;

namespace
{

int checkStartup(const QString &component, bool startsHidden)
{
    bool ready = startsHidden;
    if (!startsHidden) {
        const auto windows = QGuiApplication::allWindows();
        for (QWindow *window : windows) {
            if (auto *quickWindow = qobject_cast<QQuickWindow *>(window)) {
                QObject::connect(
                    quickWindow, &QQuickWindow::frameSwapped, qGuiApp,
                    [&ready] {
                        ready = true;
                        QCoreApplication::quit();
                    },
                    Qt::QueuedConnection);
            }
        }
        QTimer::singleShot(std::chrono::seconds(10), qGuiApp, &QCoreApplication::quit);
        QGuiApplication::exec();
    }
    if (!ready) {
        std::fprintf(stderr, "%s showed no frame on platform %s\n", qPrintable(component),
                     qPrintable(QGuiApplication::platformName()));
        return EXIT_FAILURE;
    }
    std::printf("%s is ready on platform %s\n", qPrintable(component), qPrintable(QGuiApplication::platformName()));
    return EXIT_SUCCESS;
}

} // namespace

int nexus::runShellComponent(int argc, char *argv[], const ComponentInfo &info)
{
    // Glass needs windows that can be transparent.
    QQuickWindow::setDefaultAlphaBuffer(true);
    const QGuiApplication app(argc, argv);
    const QString program = "nexus-"_L1 + info.name.toLower();
    QGuiApplication::setOrganizationName(u"nexus-os"_s);
    QGuiApplication::setApplicationName(program);
    QGuiApplication::setApplicationVersion(QStringLiteral(NEXUS_VERSION));
    QGuiApplication::setDesktopFileName("io.github.davidgelmann.Nexus"_L1 + info.name);
    // Without KDE's settings Qt knows no theme with application icons.
    QIcon::setFallbackThemeName(u"breeze"_s);
    // Closing a popup must not end the component.
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(info.description);
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption checkOption(
        u"check-startup"_s, u"Exit once the component is ready, or fail after 10 seconds. Used by tests."_s);
    parser.addOption(checkOption);
    parser.process(app);

    ComponentService &service = ComponentService::instance();
    if (service.registerAs(info.name) == ComponentService::Registration::AlreadyRunning) {
        std::fprintf(stderr, "%s is already running in this session\n", qPrintable(program));
        return EXIT_FAILURE;
    }

    QQmlApplicationEngine engine;
    engine.addImageProvider(QString::fromLatin1(IconProvider::Id), new IconProvider);
    engine.loadFromModule("Nexus."_L1 + info.name, u"Main"_s);
    if (engine.rootObjects().isEmpty()) {
        std::fprintf(stderr, "%s could not load its interface\n", qPrintable(program));
        return EXIT_FAILURE;
    }
    if (parser.isSet(checkOption)) {
        return checkStartup(program, info.startsHidden);
    }
    return QGuiApplication::exec();
}
