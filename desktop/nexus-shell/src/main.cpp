#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include <chrono>
#include <cstdio>
#include <cstdlib>

int main(int argc, char *argv[])
{
    const QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("nexus-os"));
    QGuiApplication::setApplicationName(QStringLiteral("nexus-shell"));
    QGuiApplication::setApplicationVersion(QStringLiteral(NEXUS_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.davidgelmann.NexusShell"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("NEXUS Shell, early development prototype"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption checkStartup(
        QStringLiteral("check-startup"),
        QStringLiteral("Exit after the first frame is shown, or fail after 10 seconds. Used by tests."));
    parser.addOption(checkStartup);
    parser.process(app);

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
        Qt::QueuedConnection);
    engine.loadFromModule("Nexus.Shell", "Main");

    if (!parser.isSet(checkStartup)) {
        return QGuiApplication::exec();
    }

    const auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (window == nullptr) {
        return EXIT_FAILURE;
    }
    bool frameShown = false;
    QObject::connect(
        window, &QQuickWindow::frameSwapped, &app,
        [&frameShown] {
            frameShown = true;
            QCoreApplication::quit();
        },
        Qt::QueuedConnection);
    QTimer::singleShot(std::chrono::seconds(10), &app, &QCoreApplication::quit);
    QGuiApplication::exec();

    // Closing the window or quitting early also ends the event loop, so only
    // the frame itself counts as success.
    if (!frameShown) {
        std::fprintf(stderr, "no frame was shown on platform %s\n", qPrintable(QGuiApplication::platformName()));
        return EXIT_FAILURE;
    }
    std::printf("first frame shown on platform %s\n", qPrintable(QGuiApplication::platformName()));
    return EXIT_SUCCESS;
}
