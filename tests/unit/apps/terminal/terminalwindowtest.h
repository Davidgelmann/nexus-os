#pragma once

#include "launchrequest.h"
#include "terminalview.h"

#include "apptest.h"

#include <QSettings>

#include <memory>

using namespace Qt::StringLiterals;

// Draws a full page on the alternate screen, like less or vim.
inline constexpr auto PagerScript = R"sh(
printf '\033[?1049h\033[H\033[2J'
printf '\033[1mNEXUS(1)                      User commands                      NEXUS(1)\033[0m\r\n\r\n'
printf '\033[1mNAME\033[0m\r\n       nexus-terminal - use the command line\r\n\r\n'
printf '\033[1mSYNOPSIS\033[0m\r\n       \033[1mnexus-terminal\033[0m [\033[4mfolder\033[0m]\r\n\r\n'
printf '\033[1mTEXT\033[0m\r\n       '
printf '\033[3mitalic\033[0m \033[9mstrike\033[0m \033[4:3mcurly\033[0m \033[21mdouble\033[0m \033[7mreverse\033[0m\r\n       '
printf '日本語 한국어 e\314\201 🙂 ─┬─ ▁▂▃▄▅▆▇█ ░▒▓ https://example.org/a\r\n\r\n'
printf '\033[1mCOLOURS\033[0m\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[3%dm text \033[0m' $i; done; printf '\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[9%dm text \033[0m' $i; done; printf '\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[4%dm fill \033[0m' $i; done; printf '\r\n       '
for i in 0 1 2 3 4 5 6 7; do printf '\033[97;10%dm fill \033[0m' $i; done; printf '\r\n       '
i=0; while [ $i -lt 48 ]; do printf '\033[48;2;%d;120;%dm \033[0m' $((i*5)) $((255-i*5)); i=$((i+1)); done
printf '\r\n       '
i=16; while [ $i -lt 64 ]; do printf '\033[48;5;%dm \033[0m' $i; i=$((i+1)); done
printf '\033[999;1H\033[7m Manual page nexus-terminal(1) line 1 \033[0m'
read answer
printf '\033[?1049l'
)sh";

/// The real window with real shells. Base of the tests that need one.
class TerminalWindowTest : public QObject
{
    Q_OBJECT

protected:
    std::unique_ptr<apptest::TemporaryHome> m_home;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;

    [[nodiscard]] QQuickItem *item(const QString &name) const { return apptest::findByName(m_window, name); }
    [[nodiscard]] TerminalView *view() const { return qobject_cast<TerminalView *>(item(u"view"_s)); }
    [[nodiscard]] QString text() const
    {
        const TerminalScreen &screen = view()->session()->screen();
        return terminal::textOf(screen, {{screen.firstLine(), 0}, {screen.endLine(), 0}});
    }
    [[nodiscard]] QObject *dialog(const char *name) const
    {
        return m_window->findChild<QObject *>(QString::fromLatin1(name));
    }
    [[nodiscard]] bool isOpen(const char *name) const { return dialog(name)->property("open").toBool(); }
    [[nodiscard]] int tabCount() const { return item(u"tabBar"_s)->property("tabCount").toInt(); }
    [[nodiscard]] QPoint cellPoint(int column, int row) const
    {
        const QSizeF cell = view()->cellSize();
        return view()->mapToScene(QPointF((column + 0.3) * cell.width(), (row + 0.5) * cell.height())).toPoint();
    }
    void type(const QString &command) const { view()->session()->screen().sendText(command + u'\r'); }
    void picture(const QString &name) const
    {
        QTest::qWait(500);
        QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR), u"terminal-"_s + name));
    }
    static void setMode(const QString &mode)
    {
        QSettings settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                               u"/nexus-os/nexus-shell.conf"_s,
                           QSettings::IniFormat);
        settings.setValue("appearance/colorMode", mode);
    }

    void load(const QStringList &arguments = {})
    {
        LaunchRequest::instance().set({}, arguments, m_home->path());
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_window = apptest::loadWindow(*m_engine, "Nexus.Terminal");
        QVERIFY(m_window != nullptr);
        QTRY_VERIFY(view() != nullptr);
        if (arguments.isEmpty()) {
            QTRY_VERIFY(text().contains("@nexus:~"));
        }
        // A new tab fades in.
        QTRY_COMPARE(view()->parentItem()->opacity(), 1.0);
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_home = std::make_unique<apptest::TemporaryHome>();
        qputenv("SHELL", "/bin/bash");
        QFile profile(m_home->path() + u"/.bashrc"_s);
        QVERIFY(profile.open(QIODevice::WriteOnly));
        profile.write(
            "PS1='\\[\\e]0;\\u@nexus: \\w\\a\\e[1;32m\\]\\u@nexus\\[\\e[0m\\]:\\[\\e[1;34m\\]\\w\\[\\e[0m\\]\\$ '\n"
            "alias ls='ls --color=auto'\n");
        profile.close();
        QFile pager(m_home->path() + u"/page.sh"_s);
        QVERIFY(pager.open(QIODevice::WriteOnly));
        pager.write(PagerScript);
    }

    void cleanup()
    {
        m_engine.reset();
        m_window = nullptr;
        QFile::remove(m_home->path() + u"/config/nexus-os/NexusTerminal.conf"_s);
    }
};
