#include "surfaceregion.h"

#include <QQuickWindow>
#include <QTest>

class TestSurfaceRegion : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void roundsCorners()
    {
        const QRect rect(10, 20, 100, 60);
        const QRegion region = nexus::roundedRegion(rect, 16);
        QCOMPARE(region.boundingRect(), rect);
        for (const QPoint corner : {rect.topLeft(), rect.topRight(), rect.bottomLeft(), rect.bottomRight()}) {
            QVERIFY(!region.contains(corner));
        }
        QVERIFY(region.contains(rect.center()));
        QVERIFY(region.contains(QPoint(rect.left(), rect.center().y())));
        QVERIFY(region.contains(QPoint(rect.center().x(), rect.top())));
        // The same shape from every side.
        for (int y = 0; y < rect.height(); ++y) {
            for (int x = 0; x < rect.width(); ++x) {
                const QPoint point = rect.topLeft() + QPoint(x, y);
                QCOMPARE(region.contains(rect.topLeft() + rect.bottomRight() - point), region.contains(point));
            }
        }
        // Four quarters of the corners are missing, up to the rounding.
        int area = 0;
        for (const QRect &part : region) {
            area += part.width() * part.height();
        }
        QVERIFY(qAbs(area - (100 * 60 - (4 - M_PI) * 16 * 16)) < 20);
    }

    void handlesExtremeSizes()
    {
        QVERIFY(nexus::roundedRegion(QRect(), 10).isEmpty());
        QCOMPARE(nexus::roundedRegion(QRect(0, 0, 20, 10), 0), QRegion(0, 0, 20, 10));
        QCOMPARE(nexus::roundedRegion(QRect(0, 0, 20, 10), -5), QRegion(0, 0, 20, 10));
        // A radius that does not fit makes a pill.
        QCOMPARE(nexus::roundedRegion(QRect(0, 0, 40, 10), 999), nexus::roundedRegion(QRect(0, 0, 40, 10), 5));
        QCOMPARE(nexus::roundedRegion(QRect(0, 0, 1, 1), 9), QRegion(0, 0, 1, 1));
    }

    void followsPositionAndScale()
    {
        QQuickItem parent;
        parent.setPosition({50, 40});
        parent.setSize({200, 100});
        SurfaceRegion item(&parent);
        item.setSize({100, 80});
        item.setRadius(10);
        QCOMPARE(item.region(), nexus::roundedRegion(QRect(50, 40, 100, 80), 10));
        parent.setTransformOrigin(QQuickItem::TopLeft);
        parent.setScale(0.5);
        QCOMPARE(item.region(), nexus::roundedRegion(QRect(50, 40, 50, 40), 5));
    }

    void endsWithTheSurface()
    {
        QQuickItem parent;
        SurfaceRegion item(&parent);
        item.setSize({100, 80});
        QVERIFY(!item.region().isEmpty());
        parent.setOpacity(0.2);
        QVERIFY(item.region().isEmpty());
        parent.setOpacity(1);
        QVERIFY(!item.region().isEmpty());
        parent.setVisible(false);
        QVERIFY(item.region().isEmpty());
    }

    void limitsInput()
    {
        QQuickWindow window;
        window.resize(200, 200);
        SurfaceRegion one;
        one.setParentItem(window.contentItem());
        one.setSize({50, 50});
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        // Without `input` the whole window takes clicks.
        QTest::qWait(50);
        QVERIFY(window.mask().isEmpty());

        one.setInput(true);
        window.update();
        QTRY_COMPARE(window.mask(), QRegion(0, 0, 50, 50));
        {
            SurfaceRegion two;
            two.setParentItem(window.contentItem());
            two.setPosition({100, 100});
            two.setSize({20, 20});
            two.setInput(true);
            window.update();
            QTRY_COMPARE(window.mask(), QRegion(0, 0, 50, 50) + QRegion(100, 100, 20, 20));
        }
        // The other item is gone.
        QTRY_COMPARE(window.mask(), QRegion(0, 0, 50, 50));
        // A hidden item must not turn into "no limit".
        one.setVisible(false);
        window.update();
        QTRY_VERIFY(!window.mask().isEmpty() && !window.mask().intersects(QRect(0, 0, 200, 200)));
    }
};

QTEST_MAIN(TestSurfaceRegion)
#include "tst_surfaceregion.moc"
