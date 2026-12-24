#include "systemstatus.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{

Q_LOGGING_CATEGORY(log, "nexus.updatecenter.system")

constexpr qint64 MaximumResultFile = 1024LL * 1024;

} // namespace

SystemStatus::SystemStatus(QObject *parent)
    : QObject(parent)
{
    refresh();
}

void SystemStatus::setOfflineResultFile(const QString &path)
{
    if (m_offlineResultFile != path) {
        m_offlineResultFile = path;
        refresh();
    }
}

void SystemStatus::refresh()
{
    m_controlCenter = QStandardPaths::findExecutable(u"nexus-control-center"_s);

    m_offline = {};
    m_offlineTime = 0;
    QFile file(m_offlineResultFile);
    if (!m_offlineResultFile.isEmpty() && QFileInfo(file).isFile() && file.open(QIODevice::ReadOnly)) {
        m_offline = parseOfflineResult(file.read(MaximumResultFile));
        if (m_offline.valid) {
            m_offlineTime = QFileInfo(file).lastModified().toSecsSinceEpoch();
        }
    }
    readUnattended();
    Q_EMIT changed();
}

void SystemStatus::readUnattended()
{
    // It is in sbin or bin, depending on the release.
    const QString program = u"unattended-upgrade"_s;
    if (QStandardPaths::findExecutable(program).isEmpty() &&
        QStandardPaths::findExecutable(program, {u"/usr/bin"_s, u"/usr/sbin"_s}).isEmpty()) {
        m_unattended = NotInstalled;
        return;
    }
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        m_unattended =
            status == QProcess::NormalExit && code == 0 ? parseAptConfig(process->readAllStandardOutput()) : Unknown;
        Q_EMIT changed();
    });
    connect(process, &QProcess::errorOccurred, this, [process](QProcess::ProcessError error) {
        qCWarning(log) << "apt-config did not work:" << process->errorString();
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
        }
    });
    process->start(u"apt-config"_s, {u"dump"_s}, QIODevice::ReadOnly);
}

SystemStatus::Unattended SystemStatus::parseAptConfig(const QByteArray &dump)
{
    // APT::Periodic::Unattended-Upgrade "1"; is an interval, and 0 is off.
    const auto lines = dump.split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("APT::Periodic::Unattended-Upgrade ")) {
            const QByteArray value = line.sliced(line.indexOf(' ')).replace(';', "").replace('"', "").trimmed();
            return value.isEmpty() || value == "0" ? Off : On;
        }
    }
    return dump.trimmed().isEmpty() ? Unknown : Off;
}

SystemStatus::OfflineResult SystemStatus::parseOfflineResult(const QByteArray &data)
{
    OfflineResult result;
    const auto lines = data.split('\n');
    for (const QByteArray &line : lines) {
        const qsizetype equals = line.indexOf('=');
        if (equals < 0) {
            continue;
        }
        const QByteArray key = line.first(equals).trimmed();
        const QByteArray value = line.sliced(equals + 1).trimmed();
        if (key == "Success") {
            result.valid = true;
            result.success = value == "true" || value == "1";
        } else if (key == "ErrorDetails") {
            // The file escapes line breaks.
            result.error = QString::fromUtf8(value).replace("\\n"_L1, " "_L1).simplified();
        }
    }
    return result;
}

bool SystemStatus::openRecovery() const
{
    return !m_controlCenter.isEmpty() && QProcess::startDetached(m_controlCenter, {u"--page"_s, u"recovery"_s});
}
