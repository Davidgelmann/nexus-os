#include "terminalwindowtest.h"

/// Pictures of the window for review by a person.
class TestTerminalPictures : public TerminalWindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void pictures_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QSize>("size");
        QTest::newRow("light") << u"Light"_s << QSize(1080, 720);
        QTest::newRow("dark") << u"Dark"_s << QSize(1080, 720);
        QTest::newRow("light-narrow") << u"Light"_s << QSize(480, 720);
        QTest::newRow("dark-narrow") << u"Dark"_s << QSize(480, 720);
    }

    void pictures()
    {
        QFETCH(QString, mode);
        QFETCH(QSize, size);
        setMode(mode);
        load();
        m_window->resize(size);
        const QString name = QString::fromLatin1(QTest::currentDataTag());
        type(u"clear; ls -l /etc | head -8; ls /etc /dev; printf '\\e[31merror:\\e[0m not found\\n'"_s);
        QTRY_VERIFY(text().contains("not found\n"));
        QTest::keyClick(m_window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(m_window->title().contains("@nexus"));
        QTest::keyClick(m_window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::qWait(300);
        QTest::keyClick(m_window, Qt::Key_PageDown, Qt::ControlModifier);
        picture(name + u"-ls"_s);
        type(u"sh ~/page.sh"_s);
        QTRY_VERIFY(view()->session()->screen().alternateScreen());
        picture(name + u"-page"_s);
        if (size.width() < 600) {
            QTest::keyClick(m_window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
            picture(name + u"-find"_s);
            QTest::keyClick(m_window, Qt::Key_Escape);
            QTest::keyClick(m_window, Qt::Key_Comma, Qt::ControlModifier);
            picture(name + u"-preferences"_s);
        } else {
            apptest::click(item(u"mainMenu"_s));
            picture(name + u"-menu"_s);
        }
        setMode(u"System"_s);
    }
};

QTEST_MAIN(TestTerminalPictures)
#include "tst_terminalpictures.moc"
