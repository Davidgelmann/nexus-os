#include "appearancesettings.h"

#include <QDir>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

/// Loads the real shell window, drives it with key presses and renders it.
class TestShellWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_config.isValid());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_config.path());
        QCoreApplication::setOrganizationName("nexus-os-tests");
        QCoreApplication::setApplicationName("shellwindow");
        QVERIFY(QDir().mkpath(SCREENSHOT_DIR));

        m_engine.loadFromModule("Nexus.Shell", "Main");
        QCOMPARE(m_engine.rootObjects().size(), 1);
        m_window = qobject_cast<QQuickWindow *>(m_engine.rootObjects().constFirst());
        QVERIFY(m_window != nullptr);
        m_settings = m_engine.singletonInstance<AppearanceSettings *>("Nexus.Shell", "AppearanceSettings");
        QVERIFY(m_settings != nullptr);
        m_window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }

    void shortcutsSwitchPages()
    {
        QCOMPARE(currentPage(), "home");
        QTest::keyClick(m_window, Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(currentPage(), "appearance");
        QTest::keyClick(m_window, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(currentPage(), "system");
        QTest::keyClick(m_window, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(currentPage(), "home");
    }

    void navigationWorksFromKeyboard()
    {
        QTest::keyClick(m_window, Qt::Key_Tab);
        QVERIFY(m_window->activeFocusItem() != nullptr);
        QCOMPARE(m_window->activeFocusItem()->property("text").toString(), "Home");
        QTest::keyClick(m_window, Qt::Key_Down);
        QTest::keyClick(m_window, Qt::Key_Return);
        QCOMPARE(currentPage(), "appearance");
    }

    void rejectsUnknownPage()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unknown page"));
        QMetaObject::invokeMethod(m_window, "showPage", Q_ARG(QString, "missing"));
        QCOMPARE(currentPage(), "appearance");
    }

    void rendersPagesInBothModes_data()
    {
        QTest::addColumn<QString>("page");
        QTest::addColumn<AppearanceSettings::ColorMode>("mode");
        QTest::addColumn<QColor>("background");
        QTest::addColumn<QSize>("size");
        const QSize wide(1080, 720);
        const QSize narrow(420, 720);
        const QColor light("#f3f5f6");
        const QColor dark("#0f1416");
        for (const char *page : {"home", "appearance", "system"}) {
            QTest::addRow("%s-light", page) << page << AppearanceSettings::ColorMode::Light << light << wide;
            QTest::addRow("%s-dark", page) << page << AppearanceSettings::ColorMode::Dark << dark << wide;
            QTest::addRow("%s-narrow", page) << page << AppearanceSettings::ColorMode::Dark << dark << narrow;
        }
    }

    void rendersPagesInBothModes()
    {
        QFETCH(QString, page);
        QFETCH(AppearanceSettings::ColorMode, mode);
        QFETCH(QColor, background);
        QFETCH(QSize, size);

        m_settings->setReducedMotion(true);
        m_settings->setColorMode(mode);
        m_window->resize(size);
        QMetaObject::invokeMethod(m_window, "showPage", Q_ARG(QString, page));
        QTRY_COMPARE(m_window->size(), size);
        QTRY_COMPARE(m_window->color(), background);
        QTest::qWait(50);

        const QImage image = m_window->grabWindow();
        QVERIFY(!image.isNull());
        QCOMPARE(image.pixelColor(image.width() - 2, image.height() - 2), background);
        QVERIFY(image.save(QStringLiteral(SCREENSHOT_DIR "/%1.png").arg(QTest::currentDataTag())));
    }

private:
    QString currentPage() const { return m_window->property("currentPage").toString(); }

    QTemporaryDir m_config;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
    AppearanceSettings *m_settings = nullptr;
};

QTEST_MAIN(TestShellWindow)
#include "tst_shellwindow.moc"
