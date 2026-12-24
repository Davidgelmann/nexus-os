#pragma once

#include "ptyprocess.h"
#include "terminalscreen.h"

#include <QObject>
#include <QQmlEngine>
#include <QStringList>

/// One tab of the terminal: a program in a pseudo terminal and its screen.
class TerminalSession : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// Program and arguments. Empty for the user's shell.
    Q_PROPERTY(QStringList command MEMBER m_command NOTIFY commandChanged)
    /// Where the program starts. Empty for the home folder.
    Q_PROPERTY(QString directory MEMBER m_directory NOTIFY directoryChanged)
    Q_PROPERTY(int scrollbackLines READ scrollbackLines WRITE setScrollbackLines NOTIFY scrollbackLinesChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    /// Why the program failed or did not start, or empty.
    Q_PROPERTY(QString failure READ failure NOTIFY failureChanged)
    Q_PROPERTY(int exitCode READ exitCode NOTIFY runningChanged)

public:
    explicit TerminalSession(QObject *parent = nullptr);

    [[nodiscard]] TerminalScreen &screen() { return m_screen; }
    [[nodiscard]] int scrollbackLines() const { return m_scrollbackLines; }
    void setScrollbackLines(int lines);
    /// What the program calls itself, or its name.
    [[nodiscard]] QString title() const;
    [[nodiscard]] bool running() const { return m_process.running(); }
    [[nodiscard]] QString failure() const { return m_failure; }
    [[nodiscard]] int exitCode() const { return m_exitCode; }

    void resize(int rows, int columns);

    /// Also starts it again after it ended.
    Q_INVOKABLE void start();
    /// Name of a program that closing would interrupt, or empty when only the
    /// shell waits for input.
    Q_INVOKABLE [[nodiscard]] QString busyProgram() const;
    /// Folder that the program works in now.
    Q_INVOKABLE [[nodiscard]] QString workingDirectory() const;

Q_SIGNALS:
    void commandChanged();
    void directoryChanged();
    void scrollbackLinesChanged();
    void titleChanged();
    void runningChanged();
    void failureChanged();
    void bell();
    /// The program ended without an error, or the user left the shell.
    void completed();

private:
    void setFailure(const QString &failure);
    void ended(int exitCode, int signal);
    [[nodiscard]] QString programName() const;

    TerminalScreen m_screen;
    PtyProcess m_process;
    QStringList m_command;
    QString m_directory;
    QString m_program;
    QString m_failure;
    int m_scrollbackLines = 10000;
    int m_exitCode = 0;
    // The user sent input since the program started.
    bool m_used = false;
};
