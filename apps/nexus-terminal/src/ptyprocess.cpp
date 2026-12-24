#include "ptyprocess.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLoggingCategory>

#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

// This header of glibc 2.43 does not say that its functions are C functions.
extern "C" {
#include <sys/pidfd.h>
}

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcPty, "nexus.terminal.pty")

namespace
{

// Leaves most of a frame for drawing.
constexpr qint64 ReadBudgetMs = 8;
// Small, because a few bytes can make the screen do much work, such as scrolling
// all of it, and the time is only checked between two parts.
constexpr std::size_t ReadSize = 512;
// How long to wait for output that is still on its way when the program ends
// but something it left behind keeps the terminal open.
constexpr std::chrono::milliseconds LastOutputWait{200};
// Input that a program does not read is dropped above this size.
constexpr qsizetype MaximumPending = qsizetype{64} * 1024 * 1024;

QString systemMessage(int error)
{
    return QString::fromLocal8Bit(std::generic_category().message(error));
}

struct ChildSetup {
    int terminal;
    int errorPipe;
    const char *directory;
    const char *program;
    char *const *arguments;
    char *const *environment;
};

// Runs between fork and exec in a copy of a process with several threads, so
// it may call only async-signal-safe functions and must not allocate memory.
[[noreturn]] void runChild(const ChildSetup &setup)
{
    for (int number = 1; number < NSIG; ++number) {
        signal(number, SIG_DFL);
    }
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);

    if (setsid() >= 0 && ioctl(setup.terminal, TIOCSCTTY, 0) == 0 && dup2(setup.terminal, STDIN_FILENO) >= 0 &&
        dup2(setup.terminal, STDOUT_FILENO) >= 0 && dup2(setup.terminal, STDERR_FILENO) >= 0 &&
        chdir(setup.directory) == 0) {
        // Files that a library opened without the flag.
        close_range(STDERR_FILENO + 1, ~0U, CLOSE_RANGE_CLOEXEC);
        execve(setup.program, setup.arguments, setup.environment);
    }
    const int error = errno;
    if (write(setup.errorPipe, &error, sizeof error) != sizeof error) {
        _exit(126);
    }
    _exit(127);
}

std::vector<char *> pointers(QByteArrayList &strings)
{
    std::vector<char *> result;
    result.reserve(std::size_t(strings.size()) + 1);
    for (QByteArray &string : strings) {
        result.push_back(string.data());
    }
    result.push_back(nullptr);
    return result;
}

winsize toWindowSize(int rows, int columns)
{
    winsize size{};
    size.ws_row = static_cast<unsigned short>(rows);
    size.ws_col = static_cast<unsigned short>(columns);
    return size;
}

// Collects the exit status of a program that outlives its tab.
void reapLater(pid_t pid)
{
    const int descriptor = pidfd_open(pid, 0);
    if (descriptor < 0 || QCoreApplication::instance() == nullptr) {
        if (descriptor >= 0) {
            close(descriptor);
        }
        return;
    }
    auto *notifier = new QSocketNotifier(descriptor, QSocketNotifier::Read, QCoreApplication::instance());
    QObject::connect(notifier, &QSocketNotifier::activated, notifier, [notifier, descriptor, pid] {
        notifier->setEnabled(false);
        waitpid(pid, nullptr, WNOHANG);
        close(descriptor);
        notifier->deleteLater();
    });
}

} // namespace

void PtyProcess::Descriptor::reset(int number)
{
    if (m_number >= 0) {
        close(m_number);
    }
    m_number = number;
}

PtyProcess::PtyProcess(QObject *parent)
    : QObject(parent)
{
    m_lastOutput.setSingleShot(true);
    m_lastOutput.setInterval(LastOutputWait);
    connect(&m_lastOutput, &QTimer::timeout, this, [this] {
        // On a busy computer the last output can be here, but not read yet.
        read();
        if (running()) {
            finish();
        }
    });
}

PtyProcess::~PtyProcess()
{
    m_readable.reset();
    m_writable.reset();
    m_ended.reset();
    m_terminal.reset();
    if (running() && !m_hasEnded) {
        kill(m_pid, SIGHUP);
        reapLater(m_pid);
    }
}

QString PtyProcess::start(const Command &command, int rows, int columns)
{
    Q_ASSERT(!running());
    const auto failure = [](const char *what) {
        const int error = errno;
        qCWarning(lcPty) << what << "failed:" << systemMessage(error);
        return tr("The system did not provide a terminal: %1").arg(systemMessage(error));
    };

    Descriptor terminal(posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK));
    std::array<char, 128> name{};
    if (!terminal.valid() || grantpt(terminal.get()) != 0 || unlockpt(terminal.get()) != 0 ||
        ptsname_r(terminal.get(), name.data(), name.size()) != 0) {
        return failure("Opening a pseudo terminal");
    }
    const Descriptor opened(open(name.data(), O_RDWR | O_NOCTTY | O_CLOEXEC));
    // Above 2, so that dup2() in the child cannot overwrite it.
    const Descriptor programSide(opened.valid() ? fcntl(opened.get(), F_DUPFD_CLOEXEC, 3) : -1);
    if (!programSide.valid()) {
        return failure("Opening the program's side of the terminal");
    }
    termios modes{};
    if (tcgetattr(programSide.get(), &modes) == 0) {
        // Lets Backspace remove whole characters in simple programs.
        modes.c_iflag |= IUTF8;
        tcsetattr(programSide.get(), TCSANOW, &modes);
    }
    const winsize size = toWindowSize(rows, columns);
    ioctl(programSide.get(), TIOCSWINSZ, &size);

    std::array<int, 2> errorPipe{};
    if (pipe2(errorPipe.data(), O_CLOEXEC) != 0) {
        return failure("Creating a pipe");
    }
    const Descriptor errorSource(errorPipe[0]);
    Descriptor errorTarget(errorPipe[1]);
    Descriptor childError(fcntl(errorTarget.get(), F_DUPFD_CLOEXEC, 3));

    // Everything that needs memory happens before the fork.
    QByteArrayList arguments{command.program.toLocal8Bit()};
    for (const QString &argument : command.arguments) {
        arguments.append(argument.toLocal8Bit());
    }
    QByteArrayList environment;
    const QStringList variables = command.environment.toStringList();
    for (const QString &variable : variables) {
        environment.append(variable.toLocal8Bit());
    }
    const QByteArray program = command.program.toLocal8Bit();
    const QByteArray directory = command.directory.toLocal8Bit();
    const std::vector<char *> argumentPointers = pointers(arguments);
    const std::vector<char *> environmentPointers = pointers(environment);
    const ChildSetup setup{.terminal = programSide.get(),
                           .errorPipe = childError.get(),
                           .directory = directory.constData(),
                           .program = program.constData(),
                           .arguments = argumentPointers.data(),
                           .environment = environmentPointers.data()};

    // No signal handler of this process may run in the child.
    sigset_t all;
    sigset_t previous;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &previous);
    const pid_t pid = fork();
    if (pid == 0) {
        runChild(setup);
    }
    const int forkError = errno;
    pthread_sigmask(SIG_SETMASK, &previous, nullptr);
    if (pid < 0) {
        errno = forkError;
        return failure("Starting a process");
    }

    // The pipe closes by itself when the program starts.
    errorTarget.reset();
    childError.reset();
    int childFailure = 0;
    ssize_t received = 0;
    do {
        received = ::read(errorSource.get(), &childFailure, sizeof childFailure);
    } while (received < 0 && errno == EINTR);
    if (received == sizeof childFailure) {
        waitpid(pid, nullptr, 0);
        return tr("Could not start %1 in %2: %3").arg(command.program, command.directory, systemMessage(childFailure));
    }

    m_child.reset(pidfd_open(pid, 0));
    if (!m_child.valid()) {
        const QString message = failure("Watching the process");
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
        return message;
    }
    m_pid = pid;
    m_terminal.reset(fcntl(terminal.get(), F_DUPFD_CLOEXEC, 3));
    m_readable = std::make_unique<QSocketNotifier>(m_terminal.get(), QSocketNotifier::Read);
    connect(m_readable.get(), &QSocketNotifier::activated, this, &PtyProcess::read);
    m_writable = std::make_unique<QSocketNotifier>(m_terminal.get(), QSocketNotifier::Write);
    m_writable->setEnabled(false);
    connect(m_writable.get(), &QSocketNotifier::activated, this, &PtyProcess::writePending);
    m_ended = std::make_unique<QSocketNotifier>(m_child.get(), QSocketNotifier::Read);
    connect(m_ended.get(), &QSocketNotifier::activated, this, &PtyProcess::childEnded);
    return {};
}

void PtyProcess::resize(int rows, int columns)
{
    if (m_terminal.valid()) {
        const winsize size = toWindowSize(rows, columns);
        ioctl(m_terminal.get(), TIOCSWINSZ, &size);
    }
}

void PtyProcess::write(const QByteArray &bytes)
{
    if (!m_terminal.valid() || m_hasEnded) {
        return;
    }
    if (m_pending.size() + bytes.size() > MaximumPending) {
        // Only once, because output with endless questions would fill the log.
        if (!m_dropping) {
            qCWarning(lcPty) << "Dropping input that the program does not read";
        }
        m_dropping = true;
        return;
    }
    m_dropping = false;
    m_pending += bytes;
    writePending();
}

void PtyProcess::writePending()
{
    qsizetype written = 0;
    while (written < m_pending.size()) {
        const ssize_t count =
            ::write(m_terminal.get(), m_pending.constData() + written, std::size_t(m_pending.size() - written));
        if (count > 0) {
            written += count;
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            if (count < 0 && errno != EAGAIN) {
                m_pending.clear();
                written = 0;
            }
            break;
        }
    }
    m_pending.remove(0, written);
    m_writable->setEnabled(!m_pending.isEmpty());
}

pid_t PtyProcess::foregroundGroup() const
{
    return m_terminal.valid() ? tcgetpgrp(m_terminal.get()) : -1;
}

void PtyProcess::read()
{
    std::array<char, ReadSize> buffer; // NOLINT(cppcoreguidelines-pro-type-member-init)
    QElapsedTimer elapsed;
    elapsed.start();
    bool closed = false;
    while (elapsed.elapsed() < ReadBudgetMs) {
        const ssize_t count = ::read(m_terminal.get(), buffer.data(), buffer.size());
        if (count > 0) {
            Q_EMIT output(QByteArrayView(buffer.data(), count));
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            // Linux reports EIO when no program has the terminal open.
            closed = count == 0 || errno != EAGAIN;
            break;
        }
    }
    if (closed) {
        m_readable->setEnabled(false);
    }
    Q_EMIT outputPaused();
    if (closed && m_hasEnded) {
        finish();
    }
}

void PtyProcess::childEnded()
{
    if (waitpid(m_pid, &m_status, WNOHANG) != m_pid) {
        return;
    }
    m_ended->setEnabled(false);
    m_hasEnded = true;
    if (m_readable->isEnabled()) {
        m_lastOutput.start();
    } else {
        finish();
    }
}

void PtyProcess::finish()
{
    m_lastOutput.stop();
    m_readable->setEnabled(false);
    m_writable->setEnabled(false);
    m_terminal.reset();
    m_child.reset();
    m_pending.clear();
    m_pid = -1;
    m_hasEnded = false;
    const bool signaled = WIFSIGNALED(m_status);
    Q_EMIT finished(signaled ? 0 : WEXITSTATUS(m_status), signaled ? WTERMSIG(m_status) : 0);
}
