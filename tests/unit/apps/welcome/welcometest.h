#pragma once

#include "apptest.h"

#include <QFile>
#include <QProcess>
#include <QStandardPaths>

/// What the window tests of Welcome share.
namespace welcometest
{

/// A home and a session bus of their own, set up before Qt connects to a bus.
class Environment
{
public:
    Environment()
    {
        m_daemon.start(QStringLiteral("dbus-daemon"),
                       {QStringLiteral("--session"), QStringLiteral("--print-address"), QStringLiteral("--nofork")});
        if (m_daemon.waitForStarted() && m_daemon.waitForReadyRead()) {
            qputenv("DBUS_SESSION_BUS_ADDRESS", m_daemon.readLine().trimmed());
        }
        // KService lists only applications that the desktop's menu includes.
        QDir().mkpath(path(QStringLiteral("data/applications")));
        QDir().mkpath(path(QStringLiteral("config/menus")));
        QDir().mkpath(path(QStringLiteral("config/nexus-os")));
        m_ready = write(QStringLiteral("config/menus/applications.menu"),
                        "<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\" "
                        "\"http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd\">\n"
                        "<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>\n") &&
                  qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS");
    }
    ~Environment()
    {
        m_daemon.kill();
        m_daemon.waitForFinished();
    }
    Environment(const Environment &) = delete;
    Environment &operator=(const Environment &) = delete;

    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] QString path(const QString &name) const { return m_home.path() + u'/' + name; }

    [[nodiscard]] bool write(const QString &name, const QByteArray &content) const
    {
        QFile file(path(name));
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    }

    [[nodiscard]] QByteArray read(const QString &name) const
    {
        QFile file(path(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    /// An application that creates the file `started-ID` when it runs.
    [[nodiscard]] bool install(const QString &id) const
    {
        const QString marker = path(QStringLiteral("started-") + id);
        return write(
            QStringLiteral("data/applications/%1.desktop").arg(id),
            QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nExec=touch \"%2\"\n").arg(id, marker).toUtf8());
    }

    [[nodiscard]] bool started(const QString &id) const { return QFile::exists(path(QStringLiteral("started-") + id)); }

private:
    apptest::TemporaryHome m_home;
    QProcess m_daemon;
    bool m_ready = false;
};

/// Whether the pages and the pane of glass behind them rest.
inline bool settled(QQuickWindow *window)
{
    const auto *pages = window->findChild<QQuickItem *>(QStringLiteral("pages"));
    return pages != nullptr && pages->property("settled").toBool();
}

inline bool goTo(QQuickWindow *window, int step)
{
    window->setProperty("step", step);
    return QTest::qWaitFor([window] { return settled(window); });
}

/// Saves the window as it looks once all motion has ended.
inline bool savePicture(QQuickWindow *window, const QString &name)
{
    QTest::qWait(450);
    return apptest::savePicture(window, QStringLiteral(SCREENSHOT_DIR), QStringLiteral("welcome-") + name);
}

/// Every application that a step links to.
inline QStringList linkedApplications()
{
    return {QStringLiteral("io.github.davidgelmann.NexusControlCenter"),
            QStringLiteral("io.github.davidgelmann.NexusTerminal"),
            QStringLiteral("io.github.davidgelmann.NexusSettings"),
            QStringLiteral("io.github.davidgelmann.NexusUpdateCenter"),
            QStringLiteral("io.github.davidgelmann.NexusFiles"),
            QStringLiteral("io.github.davidgelmann.NexusStore")};
}

} // namespace welcometest
