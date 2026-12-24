#include "desktopcolorscheme.h"

#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>

#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcColorScheme, "nexus.settings.colorscheme")

namespace
{

QString findProgram()
{
    // The program and the colour schemes are in different packages.
    for (const QString &scheme : {u"BreezeLight"_s, u"BreezeDark"_s}) {
        if (QStandardPaths::locate(QStandardPaths::GenericDataLocation, "color-schemes/%1.colors"_L1.arg(scheme))
                .isEmpty()) {
            return {};
        }
    }
    return QStandardPaths::findExecutable(u"plasma-apply-colorscheme"_s);
}

} // namespace

DesktopColorScheme::DesktopColorScheme(QObject *parent)
    : DesktopColorScheme(findProgram(), parent)
{
}

DesktopColorScheme::DesktopColorScheme(QString program, QObject *parent)
    : QObject(parent)
    , m_program(std::move(program))
{
}

void DesktopColorScheme::apply(bool dark)
{
    if (!available()) {
        return;
    }
    if (m_running) {
        // Two at once could finish in the wrong order.
        m_next = dark;
        return;
    }
    m_running = true;
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    const auto fail = [this, process] {
        qCWarning(lcColorScheme) << m_program << process->errorString() << process->readAll();
        Q_EMIT failed(tr("Other applications could not be switched. NEXUS itself uses the new colours."));
        process->deleteLater();
        applyNext();
    };
    connect(process, &QProcess::errorOccurred, this, [fail](QProcess::ProcessError error) {
        // Every other error is also reported by finished().
        if (error == QProcess::FailedToStart) {
            fail();
        }
    });
    connect(process, &QProcess::finished, this, [this, process, fail](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || code != 0) {
            fail();
            return;
        }
        process->deleteLater();
        Q_EMIT applied();
        applyNext();
    });
    process->start(m_program, {dark ? u"BreezeDark"_s : u"BreezeLight"_s});
}

void DesktopColorScheme::applyNext()
{
    m_running = false;
    if (const std::optional<bool> next = std::exchange(m_next, std::nullopt)) {
        apply(*next);
    }
}
