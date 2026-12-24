#pragma once

#include <QString>
#include <QVariant>

/// Writes the user's appearance settings to `nexus-shell.conf`, in the format
/// that the shell uses. ShellSettings in Nexus.ShellKit reads the file in every
/// NEXUS program and notices the change.
class AppearanceFile
{
public:
    /// Same order as Theme.Mode in Nexus.UI.
    enum class ColorMode {
        System,
        Light,
        Dark
    };

    /// Uses the user's file.
    AppearanceFile();
    explicit AppearanceFile(QString path);

    [[nodiscard]] QString path() const { return m_path; }

    // Each returns whether the value is on disk. Other keys stay as they are.
    [[nodiscard]] bool setColorMode(ColorMode mode) const;
    [[nodiscard]] bool setReducedMotion(bool reduced) const;
    [[nodiscard]] bool setReducedTransparency(bool reduced) const;

private:
    [[nodiscard]] bool store(const QString &key, const QVariant &value) const;

    QString m_path;
};
