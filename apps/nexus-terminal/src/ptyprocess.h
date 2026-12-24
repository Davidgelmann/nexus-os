#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcessEnvironment>
#include <QSocketNotifier>
#include <QStringList>
#include <QTimer>

#include <memory>

#include <sys/types.h>

/// A program that runs in a pseudo terminal of its own.
///
/// Reading stops after a few milliseconds and goes on in the next turn of the
/// event loop, so endless output neither blocks the window nor fills the
/// memory: the kernel makes the program wait.
class PtyProcess : public QObject
{
    Q_OBJECT

public:
    struct Command {
        /// Absolute path.
        QString program;
        /// Without the program name.
        QStringList arguments;
        QString directory;
        QProcessEnvironment environment;
    };

    explicit PtyProcess(QObject *parent = nullptr);
    /// Tells the programs that their terminal is gone, as closing the window
    /// of a terminal always does.
    ~PtyProcess() override;
    Q_DISABLE_COPY_MOVE(PtyProcess)

    /// Returns an empty string, or a message that says why it did not start.
    [[nodiscard]] QString start(const Command &command, int rows, int columns);
    void resize(int rows, int columns);
    void write(const QByteArray &bytes);

    [[nodiscard]] bool running() const { return m_pid > 0; }
    [[nodiscard]] pid_t pid() const { return m_pid; }
    /// Process group that gets the keyboard now, or -1.
    [[nodiscard]] pid_t foregroundGroup() const;

Q_SIGNALS:
    void output(QByteArrayView bytes);
    /// After a group of output() signals.
    void outputPaused();
    /// `signal` is 0 unless one ended the program. Its last output was sent.
    void finished(int exitCode, int signal);

private:
    /// Closes a file descriptor when it goes out of scope.
    class Descriptor
    {
    public:
        explicit Descriptor(int number = -1)
            : m_number(number)
        {
        }
        ~Descriptor() { reset(); }
        Q_DISABLE_COPY_MOVE(Descriptor)
        void reset(int number = -1);
        [[nodiscard]] int get() const { return m_number; }
        [[nodiscard]] bool valid() const { return m_number >= 0; }

    private:
        int m_number;
    };

    void read();
    void writePending();
    void childEnded();
    void finish();

    Descriptor m_terminal;
    Descriptor m_child;
    std::unique_ptr<QSocketNotifier> m_readable;
    std::unique_ptr<QSocketNotifier> m_writable;
    std::unique_ptr<QSocketNotifier> m_ended;
    QTimer m_lastOutput;
    QByteArray m_pending;
    pid_t m_pid = -1;
    int m_status = 0;
    bool m_hasEnded = false;
    bool m_dropping = false;
};
