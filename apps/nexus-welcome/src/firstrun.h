#pragma once

#include <QString>

/// Remembers whether Welcome should open by itself when the user logs in.
class FirstRun
{
public:
    /// Uses `$XDG_CONFIG_HOME/nexus-os/NexusWelcome.conf`.
    FirstRun();
    explicit FirstRun(QString path);

    /// Opens until the user has reached the last step, and afterwards only when
    /// the user asked for it.
    [[nodiscard]] bool shouldOpen() const;

    /// The user's choice, or false when there is none yet.
    [[nodiscard]] bool showAtLogin() const;
    [[nodiscard]] bool setShowAtLogin(bool show) const;
    [[nodiscard]] bool setFinished() const;

    /// Removes every `--first-run` from the arguments, because the option parser
    /// of the applications does not know it. Returns whether there was one.
    static bool takeOption(int &argc, char *argv[]);

private:
    [[nodiscard]] bool store(const QString &key, bool value) const;

    QString m_path;
};
