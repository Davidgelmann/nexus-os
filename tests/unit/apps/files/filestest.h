#pragma once

#include "fileoperations.h"
#include "filenames.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTest>

/// Helpers for tests that work with files. All of them stay in temporary
/// folders.
namespace filestest
{

/// A D-Bus session of its own, through which KIO reports changes in the trash.
/// Create it before anything uses the session bus.
class PrivateBus
{
public:
    PrivateBus()
    {
        m_daemon.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--print-address"),
                                                       QStringLiteral("--nofork")});
        if (m_daemon.waitForReadyRead(5000)) {
            qputenv("DBUS_SESSION_BUS_ADDRESS", m_daemon.readLine().trimmed());
            m_running = true;
        }
    }
    ~PrivateBus()
    {
        m_daemon.terminate();
        m_daemon.waitForFinished();
    }
    Q_DISABLE_COPY_MOVE(PrivateBus)
    [[nodiscard]] bool isRunning() const { return m_running; }

private:
    QProcess m_daemon;
    bool m_running = false;
};

inline void write(const QString &path, const QByteArray &content)
{
    QVERIFY2(QDir().mkpath(QFileInfo(path).path()), qPrintable(path));
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
    QCOMPARE(file.write(content), content.size());
}

/// Content of a file, or "<missing>".
inline QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<missing>");
}

inline QUrl url(const QString &path)
{
    return QUrl::fromLocalFile(path);
}

inline QStringList names(const QString &folder)
{
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
}

} // namespace filestest
