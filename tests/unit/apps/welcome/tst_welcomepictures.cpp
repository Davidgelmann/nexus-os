#include "welcometest.h"

using namespace Qt::StringLiterals;

/// Saves a picture of every step for review by a person. Reduce motion is on,
/// so every step is at rest as soon as it is shown.
class TestWelcomePictures : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<welcometest::Environment> m_environment;

private Q_SLOTS:
    void initTestCase()
    {
        m_environment = std::make_unique<welcometest::Environment>();
        QVERIFY(m_environment->ready());
        for (const QString &id : welcometest::linkedApplications()) {
            QVERIFY(m_environment->install(id));
        }
    }

    void pictures_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QSize>("size");
        QTest::newRow("light") << u"Light"_s << QSize(1080, 720);
        QTest::newRow("dark") << u"Dark"_s << QSize(1080, 720);
        QTest::newRow("narrow-light") << u"Light"_s << QSize(480, 720);
        QTest::newRow("narrow-dark") << u"Dark"_s << QSize(480, 720);
    }

    void pictures()
    {
        QFETCH(const QString, mode);
        QFETCH(const QSize, size);
        QVERIFY(m_environment->write(u"config/nexus-os/nexus-shell.conf"_s,
                                     "[appearance]\nreducedMotion=true\ncolorMode=" + mode.toLatin1() + "\n"));
        QQmlApplicationEngine engine;
        QQuickWindow *window = apptest::loadWindow(engine, "Nexus.Welcome");
        QVERIFY(window != nullptr);
        window->resize(size);
        QTRY_COMPARE(window->size(), size);
        const QStringList names = window->property("stepIds").toStringList();
        QVERIFY(!names.isEmpty());
        for (qsizetype i = 0; i < names.size(); ++i) {
            QVERIFY(welcometest::goTo(window, int(i)));
            QVERIFY(welcometest::savePicture(window, names.at(i) + u'-' + QLatin1StringView(QTest::currentDataTag())));
        }
    }
};

QTEST_MAIN(TestWelcomePictures)
#include "tst_welcomepictures.moc"
