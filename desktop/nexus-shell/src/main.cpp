#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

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
        QStringLiteral("Exit successfully after the first frame is shown. Used by tests."));
    parser.addOption(checkStartup);
    parser.process(app);

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
        Qt::QueuedConnection);
    engine.loadFromModule("Nexus.Shell", "Main");

    if (parser.isSet(checkStartup) && !engine.rootObjects().isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        if (window == nullptr) {
            return EXIT_FAILURE;
        }
        QObject::connect(
            window, &QQuickWindow::frameSwapped, &app,
            [] {
                std::printf("first frame shown on platform %s\n", qPrintable(QGuiApplication::platformName()));
                std::fflush(stdout);
                QCoreApplication::exit(EXIT_SUCCESS);
            },
            static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection));
    }
    return QGuiApplication::exec();
}
