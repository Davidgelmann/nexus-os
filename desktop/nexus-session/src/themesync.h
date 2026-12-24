#pragma once

#include <QObject>
#include <QString>

/// Keeps the colours of Plasma and KDE applications in step with the NEXUS
/// colour mode. Plasma's own plasma-apply-colorscheme does the change, so
/// running applications, GTK and KWin follow as they do in Plasma.
///
/// Colour schemes are stored in the user's kdeglobals, which the normal Plasma
/// session reads too. The scheme from before is therefore remembered, and
/// restore() brings it back when the session ends.
class ThemeSync : public QObject
{
    Q_OBJECT

public:
    /// `program` changes the scheme. `stateFile` remembers the user's scheme.
    ThemeSync(const QString &program, const QString &stateFile, QObject *parent = nullptr);

    /// Applies the scheme for a ShellSettings::colorMode. System keeps the
    /// brightness that Plasma has now. Returns false when it did not work.
    bool apply(int colorMode);
    /// Applies the scheme that was in use before the first apply().
    bool restore();

    [[nodiscard]] static QString lightScheme();
    [[nodiscard]] static QString darkScheme();

private:
    [[nodiscard]] bool run(const QString &scheme) const;

    QString m_program;
    QString m_stateFile;
};
