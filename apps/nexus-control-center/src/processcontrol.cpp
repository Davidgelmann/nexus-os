#include "processcontrol.h"

#include "procparser.h"
#include "systemsample.h"

#include <QLoggingCategory>
#include <QSocketNotifier>
#include <QTimer>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/syscall.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(logProcess, "nexus.controlcenter.process")

namespace
{

// The C library has no functions for these in every supported version.
int openProcess(int pid)
{
    return static_cast<int>(syscall(SYS_pidfd_open, pid, 0));
}

bool sendSignal(int descriptor, int signal)
{
    return syscall(SYS_pidfd_send_signal, descriptor, signal, nullptr, 0) == 0;
}

} // namespace

void ProcessControl::end(int pid, quint64 startTime, bool force)
{
    if (pid <= 1 || pid == getpid()) {
        Q_EMIT failed(pid, NotAllowed);
        return;
    }
    const int descriptor = openProcess(pid);
    if (descriptor < 0) {
        if (errno == ESRCH) {
            Q_EMIT ended(pid);
        } else {
            qCWarning(logProcess, "Process %d cannot be opened: %s", pid, std::strerror(errno));
            Q_EMIT failed(pid, Failed);
        }
        return;
    }
    // From here on the PID cannot be given to another process unnoticed: the
    // signal goes to the descriptor, and this check tells whom it stands for.
    const QString folder = "/proc/"_L1 + QString::number(pid);
    const auto stat = procparser::processStat(readFile(folder + "/stat"_L1));
    const auto status = procparser::processStatus(readFile(folder + "/status"_L1));
    if (!stat || !status || stat->startTime != startTime) {
        close(descriptor);
        Q_EMIT ended(pid);
        return;
    }
    if (!std::ranges::all_of(status->users, [](uint id) { return id == getuid(); })) {
        close(descriptor);
        Q_EMIT failed(pid, NotAllowed);
        return;
    }
    if (!sendSignal(descriptor, force ? SIGKILL : SIGTERM)) {
        const int error = errno;
        close(descriptor);
        if (error == ESRCH) {
            Q_EMIT ended(pid);
        } else {
            qCWarning(logProcess, "Process %d cannot be ended: %s", pid, std::strerror(error));
            Q_EMIT failed(pid, error == EPERM ? NotAllowed : Failed);
        }
        return;
    }
    watch(descriptor, pid, startTime, force);
}

void ProcessControl::watch(int descriptor, int pid, quint64 startTime, bool forced)
{
    // The descriptor becomes readable when the process ends.
    auto *notifier = new QSocketNotifier(descriptor, QSocketNotifier::Read, this);
    connect(notifier, &QObject::destroyed, [descriptor] { close(descriptor); });
    connect(notifier, &QSocketNotifier::activated, this, [this, notifier, pid] {
        notifier->setEnabled(false);
        notifier->deleteLater();
        Q_EMIT ended(pid);
    });
    QTimer::singleShot(m_patience, notifier, [this, notifier, pid, startTime, forced] {
        if (notifier->isEnabled()) {
            notifier->setEnabled(false);
            notifier->deleteLater();
            Q_EMIT stillRunning(pid, startTime, forced);
        }
    });
}
