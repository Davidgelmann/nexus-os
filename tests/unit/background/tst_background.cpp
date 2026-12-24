#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

/// Shows DesktopPicture in a window and looks at the pixels.
class TestBackground : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Larger than the window, with another shape.
        QVERIFY(save(Qt::red, "red.png"));
        QVERIFY(save(Qt::blue, "50% #1 blue.png"));
        QFile broken(m_work.filePath("broken.png"));
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("not a picture");
    }

    void init()
    {
        m_view = std::make_unique<QQuickView>();
        m_view->setResizeMode(QQuickView::SizeRootObjectToView);
        m_view->resize(200, 100);
        m_view->loadFromModule("Nexus.Background", "DesktopPicture");
        QCOMPARE(m_view->status(), QQuickView::Ready);
        m_view->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
        m_wallpaper = pixel();
        QVERIFY(m_wallpaper != QColor(Qt::red) && m_wallpaper != QColor(Qt::black));
    }

    void showsPictures()
    {
        show("red.png");
        QTRY_VERIFY(shows(QColor(Qt::red)));
        const auto *current = picture();
        QVERIFY(current);
        // Decoded at the size of the screen, not of the file.
        QCOMPARE(current->property("implicitHeight").toInt(), 200);
        QCOMPARE(current->property("implicitWidth").toInt(), 200);

        show("50% #1 blue.png");
        QTRY_VERIFY(shows(QColor(Qt::blue)));
        m_view->rootObject()->setProperty("source", QUrl());
        QTRY_VERIFY(shows(m_wallpaper));
        QTRY_VERIFY(!picture());
    }

    void fadesBetweenPictures()
    {
        show("red.png");
        QTRY_VERIFY(shows(QColor(Qt::red)));
        show("50% #1 blue.png");
        // Both pictures are visible for a moment, and never the wallpaper.
        QTRY_VERIFY(pixel().red() > 20 && pixel().blue() > 20);
        QVERIFY(pixel().green() <= 2);
        QTRY_VERIFY(shows(QColor(Qt::blue)));
    }

    void brokenPictureGivesWallpaper()
    {
        const QSignalSpy failed(m_view->rootObject(), SIGNAL(failed()));
        show("red.png");
        QTRY_VERIFY(shows(QColor(Qt::red)));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("broken.png"));
        show("broken.png");
        QTRY_COMPARE(failed.count(), 1);
        QTRY_VERIFY(shows(m_wallpaper));
        // It recovers with the next good picture.
        show("red.png");
        QTRY_VERIFY(m_view->rootObject()->property("settled").toBool());
        QTRY_VERIFY(shows(QColor(Qt::red)));
    }

    void lastOfQuickChangesWins()
    {
        for (int i = 0; i < 5; ++i) {
            show("red.png");
            QTest::qWait(i * 20);
            show("50% #1 blue.png");
            QTest::qWait(i * 20);
        }
        QTRY_VERIFY(m_view->rootObject()->property("settled").toBool());
        QTRY_VERIFY(shows(QColor(Qt::blue)));
        show("red.png");
        m_view->rootObject()->setProperty("source", QUrl());
        QTRY_VERIFY(m_view->rootObject()->property("settled").toBool());
        QTRY_VERIFY(shows(m_wallpaper));
    }

    // The picture is read again when the screen changes its size.
    void pictureThatDisappearsGivesWallpaper()
    {
        QVERIFY(save(Qt::red, "gone.png"));
        show("gone.png");
        QTRY_VERIFY(shows(QColor(Qt::red)));
        QVERIFY(QFile::remove(m_work.filePath("gone.png")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("gone.png"));
        m_view->resize(300, 100);
        QTRY_VERIFY(!picture());
        QTRY_VERIFY(shows(m_wallpaper));
        show("red.png");
        QTRY_VERIFY(shows(QColor(Qt::red)));
    }

    // Filling the screen with a thin strip would need gigabytes of memory.
    void refusesExtremeShapes()
    {
        QImage strip(30000, 1, QImage::Format_RGB32);
        strip.fill(Qt::red);
        QVERIFY(strip.save(m_work.filePath("strip.png")));
        const QSignalSpy failed(m_view->rootObject(), SIGNAL(failed()));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("needs too much memory"));
        show("strip.png");
        QTRY_VERIFY(m_view->rootObject()->property("settled").toBool());
        QCOMPARE(failed.count(), 1);
        QTRY_VERIFY(shows(m_wallpaper));
    }

private:
    bool save(const QColor &color, const QString &name)
    {
        QImage image(1000, 1000, QImage::Format_RGB32);
        image.fill(color);
        return image.save(m_work.filePath(name));
    }

    void show(const QString &name)
    {
        m_view->rootObject()->setProperty("source", QUrl::fromLocalFile(m_work.filePath(name)));
    }

    [[nodiscard]] QQuickItem *picture() const
    {
        return m_view->rootObject()->property("current").value<QQuickItem *>();
    }

    /// Blending in software gives 1 instead of 0 on some processors.
    // The software renderer rounds differently on some processors.
    bool shows(const QColor &color)
    {
        const QColor seen = pixel();
        return qAbs(seen.red() - color.red()) <= 2 && qAbs(seen.green() - color.green()) <= 2 &&
               qAbs(seen.blue() - color.blue()) <= 2;
    }

    [[nodiscard]] QColor pixel() const
    {
        const QColor color = m_view->grabWindow().pixelColor(100, 50);
        const auto snap = [](int value) { return value <= 1 ? 0 : value; };
        return {snap(color.red()), snap(color.green()), snap(color.blue())};
    }

    QTemporaryDir m_work;
    std::unique_ptr<QQuickView> m_view;
    QColor m_wallpaper;
};

QTEST_MAIN(TestBackground)
#include "tst_background.moc"
