#include "themesync.h"

#include <KConfig>
#include <KConfigGroup>

#include <QColor>
#include <QLoggingCategory>
#include <QProcess>
#include <QSettings>

#include <chrono>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcTheme, "nexus.session.theme")

namespace
{

constexpr int DarkMode = 2;
constexpr int SystemMode = 0;

QString previousSchemeKey()
{
    return u"theme/previousColorScheme"_s;
}

/// KConfig stores colours as "r,g,b" or as "#rrggbb".
bool isDark(const QStringList &color)
{
    QColor parsed;
    if (color.size() >= 3) {
        parsed = QColor(color[0].toInt(), color[1].toInt(), color[2].toInt());
    } else if (color.size() == 1) {
        parsed = QColor::fromString(color[0]);
    }
    return parsed.isValid() && parsed.lightnessF() < 0.5F;
}

/// A scheme name becomes a program argument, so it must not look like an
/// option or a path.
bool isSchemeName(const QString &name)
{
    return !name.isEmpty() && !name.startsWith(u'-') && !name.contains(u'/');
}

} // namespace

ThemeSync::ThemeSync(const QString &program, const QString &stateFile, QObject *parent)
    : QObject(parent)
    , m_program(program)
    , m_stateFile(stateFile)
{
}

QString ThemeSync::lightScheme()
{
    return u"NexusLight"_s;
}

QString ThemeSync::darkScheme()
{
    return u"NexusDark"_s;
}

bool ThemeSync::apply(int colorMode)
{
    // Opened each time, because other programs change this file.
    const KConfig globals(u"kdeglobals"_s);
    const QString current = globals.group(u"General"_s).readEntry("ColorScheme", u"BreezeLight"_s);
    const bool ours = current == lightScheme() || current == darkScheme();
    if (!ours) {
        QSettings state(m_stateFile, QSettings::IniFormat);
        state.setValue(previousSchemeKey(), current);
        state.sync();
        if (state.status() != QSettings::NoError) {
            // Without this the user's colours could not be given back.
            qCWarning(lcTheme) << "Cannot save the colour scheme to" << m_stateFile;
            return false;
        }
    }

    bool dark = colorMode == DarkMode;
    if (colorMode == SystemMode) {
        dark = ours ? current == darkScheme()
                    : isDark(globals.group(u"Colors:Window"_s).readEntry("BackgroundNormal", QStringList()));
    }
    const QString wanted = dark ? darkScheme() : lightScheme();
    return current == wanted || run(wanted);
}

bool ThemeSync::restore()
{
    QSettings state(m_stateFile, QSettings::IniFormat);
    const QString previous = state.value(previousSchemeKey()).toString();
    if (previous.isEmpty()) {
        return true;
    }
    if (!isSchemeName(previous)) {
        qCWarning(lcTheme) << "Ignoring the stored colour scheme" << previous;
        state.remove(previousSchemeKey());
        return false;
    }
    // Keep a scheme that the user picked in the system settings meanwhile.
    const QString current = KConfig(u"kdeglobals"_s).group(u"General"_s).readEntry("ColorScheme", u"BreezeLight"_s);
    if ((current == lightScheme() || current == darkScheme()) && !run(previous)) {
        return false; // Remembered, so the next call can try again.
    }
    state.remove(previousSchemeKey());
    return true;
}

bool ThemeSync::run(const QString &scheme) const
{
    if (m_program.isEmpty()) {
        qCWarning(lcTheme) << "plasma-apply-colorscheme is not installed. Plasma applications keep their colours.";
        return false;
    }
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // The program shows no window. This lets it work before KWin starts and
    // after it ended.
    environment.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(QProcess::ForwardedChannels);
    process.start(m_program, {scheme});
    constexpr auto limit = std::chrono::milliseconds(std::chrono::seconds(10));
    if (!process.waitForFinished(int(limit.count())) || process.exitStatus() != QProcess::NormalExit ||
        process.exitCode() != 0) {
        qCWarning(lcTheme) << "Could not apply the colour scheme" << scheme << process.errorString();
        process.kill();
        process.waitForFinished();
        return false;
    }
    return true;
}
