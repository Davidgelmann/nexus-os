#include "iconprovider.h"

#include <QDir>
#include <QIcon>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

/// Uses an icon theme with two plain icons: a red one and the blue generic
/// application icon.
class TestIcons : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        const QString folder = m_work.filePath("test/apps");
        QVERIFY(QDir().mkpath(folder));
        QFile index(m_work.filePath("test/index.theme"));
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write("[Icon Theme]\nName=Test\nComment=Test\nDirectories=apps\n[apps]\nSize=64\nType=Scalable\n"
                    "MinSize=8\nMaxSize=512\n");
        index.close();
        QVERIFY(save(Qt::red, folder + "/red.png"_L1));
        QVERIFY(save(Qt::blue, folder + "/application-x-executable.png"_L1));
        QVERIFY(save(Qt::green, m_work.filePath("50% green.png")));
        QFile broken(m_work.filePath("broken.png"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("not a picture");
        QIcon::setThemeSearchPaths({m_work.path()});
        QIcon::setThemeName(u"test"_s);
    }

    void loads_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QColor>("color");
        const QColor generic = Qt::blue;
        QTest::newRow("name") << "red" << QColor(Qt::red);
        QTest::newRow("path") << QString::fromLatin1(QUrl::toPercentEncoding(m_work.filePath("50% green.png")))
                              << QColor(Qt::green);
        QTest::newRow("unknown name") << "no-such-icon" << generic;
        QTest::newRow("empty") << "" << generic;
        QTest::newRow("missing path") << "/does/not/exist.png" << generic;
        QTest::newRow("broken file") << m_work.filePath("broken.png") << generic;
        QTest::newRow("folder") << "/usr" << generic;
    }

    void loads()
    {
        QFETCH(QString, id);
        QFETCH(QColor, color);
        IconProvider provider;
        QSize size;
        const QPixmap pixmap = provider.requestPixmap(id, &size, QSize(32, 32));
        QCOMPARE(pixmap.size(), QSize(32, 32));
        QCOMPARE(size, pixmap.size());
        QCOMPARE(pixmap.toImage().pixelColor(16, 16), color);
    }

    void hasDefaultSize()
    {
        IconProvider provider;
        QCOMPARE(provider.requestPixmap("red", nullptr, QSize()).size(), QSize(64, 64));
    }

    void survivesMissingTheme()
    {
        QIcon::setThemeName(u"none"_s);
        QIcon::setThemeSearchPaths({});
        IconProvider provider;
        const QPixmap pixmap = provider.requestPixmap("red", nullptr, QSize(32, 32));
        QCOMPARE(pixmap.size(), QSize(32, 32));
    }

private:
    static bool save(const QColor &color, const QString &path)
    {
        QImage image(64, 64, QImage::Format_ARGB32);
        image.fill(color);
        return image.save(path);
    }

    QTemporaryDir m_work;
};

QTEST_MAIN(TestIcons)
#include "tst_icons.moc"
