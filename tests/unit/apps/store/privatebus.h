#pragma once

#include <QByteArray>
#include <QProcess>
#include <QTemporaryDir>

/// A message bus for one test program. Start it before anything uses D-Bus.
class PrivateBus
{
public:
    /// `variable` is DBUS_SESSION_BUS_ADDRESS or DBUS_SYSTEM_BUS_ADDRESS.
    explicit PrivateBus(const char *variable)
    {
        // The session configuration also serves as a system bus here: it lets
        // everybody own names, which the real system bus does not.
        m_process.start(QStringLiteral("dbus-daemon"),
                        {QStringLiteral("--session"), QStringLiteral("--print-address"), QStringLiteral("--nofork")});
        if (m_process.waitForStarted() && m_process.waitForReadyRead()) {
            m_address = m_process.readLine().trimmed();
            qputenv(variable, m_address);
        }
    }
    ~PrivateBus()
    {
        m_process.terminate();
        m_process.waitForFinished();
    }
    PrivateBus(const PrivateBus &) = delete;
    PrivateBus &operator=(const PrivateBus &) = delete;
    PrivateBus(PrivateBus &&) = delete;
    PrivateBus &operator=(PrivateBus &&) = delete;

    [[nodiscard]] QString address() const { return QString::fromUtf8(m_address); }

private:
    QProcess m_process;
    QByteArray m_address;
};
