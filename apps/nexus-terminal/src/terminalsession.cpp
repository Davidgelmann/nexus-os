#include "terminalsession.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <cstring>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSession, "nexus.terminal.session")

namespace
{

bool isProgram(const QString &path)
{
    const QFileInfo file(path);
    return file.isAbsolute() && file.isFile() && file.isExecutable();
}

QString userShell()
{
    const QString chosen = qEnvironmentVariable("SHELL");
    if (isProgram(chosen)) {
        return chosen;
    }
    std::array<char, 4096> buffer{};
    passwd entry{};
    passwd *found = nullptr;
    if (getpwuid_r(getuid(), &entry, buffer.data(), buffer.size(), &found) == 0 && found != nullptr) {
        const QString shell = QFile::decodeName(found->pw_shell);
        if (isProgram(shell)) {
            return shell;
        }
    }
    return u"/bin/sh"_s;
}

QProcessEnvironment programEnvironment(const QString &shell)
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // Left over when the terminal itself was started from another terminal.
    for (const QString &name :
         {u"COLUMNS"_s, u"LINES"_s, u"VTE_VERSION"_s, u"KONSOLE_VERSION"_s, u"WINDOWID"_s, u"TERM_PROGRAM_VERSION"_s,
          u"TERMCAP"_s, u"XDG_ACTIVATION_TOKEN"_s, u"DESKTOP_STARTUP_ID"_s}) {
        environment.remove(name);
    }
    environment.insert(u"TERM"_s, u"xterm-256color"_s);
    environment.insert(u"COLORTERM"_s, u"truecolor"_s);
    environment.insert(u"TERM_PROGRAM"_s, u"nexus-terminal"_s);
    environment.insert(u"SHELL"_s, shell);
    return environment;
}

} // namespace

TerminalSession::TerminalSession(QObject *parent)
    : QObject(parent)
    , m_screen(24, 80)
{
    connect(&m_process, &PtyProcess::output, &m_screen, &TerminalScreen::feed);
    connect(&m_process, &PtyProcess::outputPaused, &m_screen, &TerminalScreen::flush);
    connect(&m_process, &PtyProcess::finished, this, &TerminalSession::ended);
    connect(&m_screen, &TerminalScreen::output, this, [this](const QByteArray &bytes) {
        m_used = m_used || !m_screen.isAnswering();
        m_process.write(bytes);
    });
    connect(&m_screen, &TerminalScreen::titleChanged, this, &TerminalSession::titleChanged);
    connect(&m_screen, &TerminalScreen::bell, this, &TerminalSession::bell);
}

void TerminalSession::setScrollbackLines(int lines)
{
    lines = std::max(lines, 0);
    if (m_scrollbackLines == lines) {
        return;
    }
    m_scrollbackLines = lines;
    m_screen.setScrollbackLimit(lines);
    Q_EMIT scrollbackLinesChanged();
}

QString TerminalSession::title() const
{
    return m_screen.title().isEmpty() ? programName() : m_screen.title();
}

QString TerminalSession::programName() const
{
    return m_program.isEmpty() ? tr("Terminal") : QFileInfo(m_program).fileName();
}

void TerminalSession::resize(int rows, int columns)
{
    const int oldRows = m_screen.rows();
    const int oldColumns = m_screen.columns();
    m_screen.resize(rows, columns);
    if (m_screen.rows() != oldRows || m_screen.columns() != oldColumns) {
        m_process.resize(m_screen.rows(), m_screen.columns());
    }
}

void TerminalSession::start()
{
    if (running()) {
        return;
    }
    const QString shell = userShell();
    PtyProcess::Command command{.program = shell,
                                .arguments = {},
                                .directory = m_directory.isEmpty() ? QDir::homePath() : m_directory,
                                .environment = programEnvironment(shell)};
    if (!m_command.isEmpty()) {
        const QString &name = m_command.constFirst();
        command.program =
            name.contains(u'/') ? QDir(command.directory).absoluteFilePath(name) : QStandardPaths::findExecutable(name);
        command.arguments = m_command.sliced(1);
        if (command.program.isEmpty()) {
            setFailure(tr("There is no program named “%1”.").arg(name));
            return;
        }
    }
    if (!m_program.isEmpty()) {
        m_screen.resetModes();
    }
    m_program = command.program;
    m_used = false;
    setFailure(m_process.start(command, m_screen.rows(), m_screen.columns()));
    Q_EMIT titleChanged();
    Q_EMIT runningChanged();
}

void TerminalSession::setFailure(const QString &failure)
{
    if (m_failure != failure) {
        m_failure = failure;
        Q_EMIT failureChanged();
    }
}

void TerminalSession::ended(int exitCode, int signal)
{
    qCDebug(lcSession) << m_program << "ended with code" << exitCode << "signal" << signal;
    m_exitCode = exitCode;
    if (signal != 0) {
        setFailure(tr("%1 was ended by signal %2 (%3).")
                       .arg(programName(), QString::number(signal), QString::fromLocal8Bit(sigdescr_np(signal))));
    } else if (exitCode != 0 && !(m_command.isEmpty() && m_used)) {
        // A shell that the user leaves only repeats the code of the last command.
        setFailure(tr("%1 ended with exit code %2.").arg(programName(), QString::number(exitCode)));
    }
    Q_EMIT runningChanged();
    if (m_failure.isEmpty()) {
        Q_EMIT completed();
    }
}

QString TerminalSession::busyProgram() const
{
    if (!running()) {
        return {};
    }
    const pid_t group = m_process.foregroundGroup();
    if (m_command.isEmpty() && (group <= 0 || group == m_process.pid())) {
        return {};
    }
    // The program that leads the group may be gone while others in it run.
    QFile name(u"/proc/%1/comm"_s.arg(group));
    const QString program =
        name.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(name.readAll()).trimmed() : QString();
    return program.isEmpty() ? tr("A program") : program;
}

QString TerminalSession::workingDirectory() const
{
    if (running()) {
        const QString directory = QFile::symLinkTarget(u"/proc/%1/cwd"_s.arg(m_process.pid()));
        if (QFileInfo(directory).isDir()) {
            return directory;
        }
    }
    return m_directory;
}
