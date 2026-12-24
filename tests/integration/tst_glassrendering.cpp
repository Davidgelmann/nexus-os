#include "appearancesettings.h"

#include <QAnimationDriver>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSGRendererInterface>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <memory>

namespace
{

constexpr int frameStep = 16;

/// Moves animations by a fixed step per frame, so slow rendering cannot change
/// what a frame shows.
class SteppedClock : public QAnimationDriver
{
public:
    void nextFrame()
    {
        m_elapsed += frameStep;
        advanceAnimation();
    }

    void advance() override {}
    qint64 elapsed() const override { return m_elapsed; }

protected:
    // Qt counts from zero each time the first animation starts.
    void start() override
    {
        m_elapsed = 0;
        QAnimationDriver::start();
    }

private:
    qint64 m_elapsed = 0;
};

int difference(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b)),
                     std::abs(qAlpha(a) - qAlpha(b))});
}

/// Mean pixel difference between two pictures inside `area` but not `hole`.
double meanDifference(const QImage &first, const QImage &second, const QRect &area, const QRect &hole = {})
{
    qint64 sum = 0;
    qint64 count = 0;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            if (!hole.contains(x, y)) {
                sum += difference(first.pixel(x, y), second.pixel(x, y));
                ++count;
            }
        }
    }
    return static_cast<double>(sum) / static_cast<double>(std::max<qint64>(count, 1));
}

} // namespace

/// Draws glass with OpenGL and looks at the pixels. The other tests use Qt's
/// software renderer, which never runs a shader. Start it with
/// glass-rendering.sh.
class TestGlassRendering : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Settings are read from and written to a folder of this test.
        QVERIFY(m_config.isValid());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_config.path());
        QCoreApplication::setOrganizationName("nexus-os-tests");
        QCoreApplication::setApplicationName("glassrendering");
        QVERIFY(QDir().mkpath(SCREENSHOT_DIR "/frames"));
        m_clock.install();
    }

    // Shader and QML problems are reported as warnings.
    void init() { QTest::failOnWarning(QRegularExpression(".")); }

    void rendersPages_data()
    {
        QTest::addColumn<QString>("page");
        QTest::addColumn<AppearanceSettings::ColorMode>("mode");
        for (const char *page : {"home", "appearance", "system"}) {
            QTest::addRow("%s-light", page) << page << AppearanceSettings::ColorMode::Light;
            QTest::addRow("%s-dark", page) << page << AppearanceSettings::ColorMode::Dark;
        }
    }

    void rendersPages()
    {
        QFETCH(QString, page);
        QFETCH(AppearanceSettings::ColorMode, mode);
        const Shell shell = openShell();
        QVERIFY(shell.window != nullptr);
        shell.settings->setColorMode(mode);
        showPage(shell, page);
        settle();

        const QImage image = shell.window->grabWindow();
        QCOMPARE(image.size(), shell.window->size());
        QVERIFY(meanDifference(image, filled(image, image.pixel(0, 0)), image.rect()) > 0.5);
        QVERIFY(image.save(QStringLiteral(SCREENSHOT_DIR "/glass-%1.png").arg(QTest::currentDataTag())));
    }

    /// Only for previews: saves each page change frame by frame.
    void recordsPageChanges()
    {
        const int frames = qEnvironmentVariableIntValue("NEXUS_GLASS_FRAMES");
        if (frames == 0) {
            QSKIP("No frames requested.");
        }
        const Shell shell = openShell();
        QVERIFY(shell.window != nullptr);
        shell.settings->setColorMode(AppearanceSettings::ColorMode::Dark);
        shell.settings->setReducedMotion(false);
        settle();
        for (const char *page : {"appearance", "system", "home"}) {
            const QImage before = shell.window->grabWindow();
            showPage(shell, page);
            QList<QImage> images;
            for (int frame = 0; frame < frames; ++frame) {
                // Qt starts new animations from the event loop.
                QCoreApplication::processEvents();
                m_clock.nextFrame();
                const QString name = QStringLiteral(SCREENSHOT_DIR "/frames/%1-%2.png")
                                         .arg(QLatin1StringView(page))
                                         .arg(frame, 3, 10, QLatin1Char('0'));
                images.append(shell.window->grabWindow());
                QVERIFY(images.constLast().save(name));
            }
            // A page that appears at once would look the same in every frame.
            QVERIFY2(images.constLast() != before, "the page did not change");
            QVERIFY2(std::any_of(images.cbegin(), images.cend(),
                                 [&](const QImage &image) { return image != before && image != images.constLast(); }),
                     "the page change was not animated");
            settle();
        }
    }

    void glassBendsTheWallpaper()
    {
        const Scene scene = openScene("GlassScene {\n"
                                      "    anchors.fill: parent\n"
                                      "    GlassSurface { objectName: 'glass'; x: 60; y: 30; width: 500; height: 300\n"
                                      "        elevation: 0; tint: 'transparent' }\n"
                                      "}\n");
        QVERIFY(scene.window != nullptr);
        // Black and white ribbons are the pattern behind the glass. Without
        // tint and rim, only the glass itself can change it.
        setColors(scene, {{"wallpaperBase", "black"},
                          {"wallpaperPrimary", "white"},
                          {"wallpaperSecondary", "white"},
                          {"wallpaperHighlight", "white"},
                          {"glassRim", "transparent"},
                          {"glassShadow", "transparent"}});
        const QImage glass = grab(scene);
        scene.glass->setVisible(false);
        const QImage wallpaper = grab(scene);

        const QRect pane(60, 30, 500, 300);
        const QRect middle = pane.adjusted(40, 40, -40, -40);
        QVERIFY2(meanDifference(wallpaper, filled(wallpaper, wallpaper.pixel(0, 0)), pane) > 5,
                 "the wallpaper has no pattern to bend");
        const double edge =
            meanDifference(glass, wallpaper, pane.adjusted(4, 4, -4, -4), pane.adjusted(16, 16, -16, -16));
        const double centre = meanDifference(glass, wallpaper, middle);
        QVERIFY2(edge > 1, qPrintable(QStringLiteral("the edge differs by only %1").arg(edge)));
        QVERIFY2(edge > centre,
                 qPrintable(QStringLiteral("the edge differs by %1, the middle by %2").arg(edge).arg(centre)));
        QCOMPARE(glass.pixel(700, 500), wallpaper.pixel(700, 500));

        // Graphics systems disagree on which way up a texture is. The middle
        // must resemble what is behind it, not the mirrored picture.
        const double mirrored = meanDifference(glass, wallpaper.flipped(Qt::Vertical), middle);
        QVERIFY2(centre < mirrored,
                 qPrintable(QStringLiteral("differs by %1, mirrored by %2").arg(centre).arg(mirrored)));
    }

    void rimOnlyLightsTheEdge()
    {
        const Scene scene =
            openScene("GlassScene {\n"
                      "    anchors.fill: parent\n"
                      "    GlassSurface { objectName: 'glass'; x: 60; y: 30; width: 500; height: 300 }\n"
                      "}\n");
        QVERIFY(scene.window != nullptr);
        const QImage withRim = grab(scene);
        setColors(scene, {{"glassRim", "transparent"}});
        const QImage withoutRim = grab(scene);
        int brightest = 0;
        for (int y = 28; y < 40; ++y) {
            brightest = std::max(brightest, difference(withRim.pixel(310, y), withoutRim.pixel(310, y)));
        }
        QVERIFY2(brightest >= 8, qPrintable(QStringLiteral("the rim changes pixels by only %1").arg(brightest)));
        QVERIFY(difference(withRim.pixel(310, 180), withoutRim.pixel(310, 180)) <= 2);
    }

    void compositorGlassIsTranslucent()
    {
        const Scene scene =
            openScene("GlassSurface { objectName: 'glass'; x: 200; y: 150; width: 400; height: 200 }\n");
        QVERIFY(scene.window != nullptr);
        const QImage image = grab(scene);
        const int inside = qAlpha(image.pixel(400, 250));
        QVERIFY2(inside > 0 && inside < 255, qPrintable(QStringLiteral("alpha inside is %1").arg(inside)));
        QCOMPARE(qAlpha(image.pixel(5, 5)), 0);
        QCOMPARE(qAlpha(image.pixel(795, 595)), 0);
        QVERIFY2(qAlpha(image.pixel(400, 353)) > 0, "there is no shadow below the pane");
        // Rounded corners leave the pane's own corner almost empty.
        QVERIFY(qAlpha(image.pixel(200, 150)) < inside);

        scene.glass->setProperty("elevation", 0);
        QCOMPARE(qAlpha(grab(scene).pixel(400, 353)), 0);
    }

    void reducedTransparencyIsSolid_data()
    {
        QTest::addColumn<QString>("content");
        const QString glass("GlassSurface { objectName: 'glass'; x: 200; y: 150; width: 400; height: 200\n"
                            "    solidColor: '#336699' }\n");
        QTest::newRow("in a scene") << "GlassScene { anchors.fill: parent\n" + glass + "}\n";
        QTest::newRow("alone") << glass;
    }

    void reducedTransparencyIsSolid()
    {
        QFETCH(QString, content);
        const Scene scene = openScene(content);
        QVERIFY(scene.window != nullptr);
        QVERIFY(!scene.glass->property("solid").toBool());
        QVERIFY(QColor(grab(scene).pixel(400, 250)) != QColor("#336699"));
        scene.theme->setProperty("reducedTransparency", true);
        QVERIFY(scene.glass->property("solid").toBool());
        const QImage image = grab(scene);
        for (const QPoint point : {QPoint(400, 250), QPoint(400, 156), QPoint(206, 250)}) {
            QCOMPARE(image.pixelColor(point), QColor("#336699"));
        }
    }

private:
    struct Shell {
        std::unique_ptr<QQmlApplicationEngine> engine;
        QQuickWindow *window = nullptr;
        AppearanceSettings *settings = nullptr;
    };

    struct Scene {
        std::unique_ptr<QQmlEngine> engine;
        std::unique_ptr<QObject> root;
        QQuickWindow *window = nullptr;
        QQuickItem *glass = nullptr;
        QObject *theme = nullptr;
    };

    /// True once the window is on screen and drawn with OpenGL.
    static bool isDrawnWithOpenGl(QQuickWindow *window)
    {
        if (!QTest::qWaitForWindowExposed(window)) {
            qWarning() << "the window was not shown";
            return false;
        }
        const auto api = window->rendererInterface()->graphicsApi();
        if (api != QSGRendererInterface::OpenGL) {
            qWarning() << "drawn with" << api << "instead of OpenGL";
            return false;
        }
        return true;
    }

    static Shell openShell()
    {
        Shell shell;
        shell.engine = std::make_unique<QQmlApplicationEngine>();
        shell.engine->loadFromModule("Nexus.Shell", "Main");
        auto *window = qobject_cast<QQuickWindow *>(shell.engine->rootObjects().value(0));
        shell.settings = shell.engine->singletonInstance<AppearanceSettings *>("Nexus.Shell", "AppearanceSettings");
        if (window != nullptr && shell.settings != nullptr && isDrawnWithOpenGl(window)) {
            shell.settings->setReducedMotion(true);
            shell.window = window;
        }
        return shell;
    }

    /// Shows `content` in a transparent window of 800 by 600 pixels. It must
    /// hold a GlassSurface with the object name "glass".
    static Scene openScene(const QString &content)
    {
        Scene scene;
        scene.engine = std::make_unique<QQmlEngine>();
        QQmlComponent component(scene.engine.get());
        component.setData("import QtQuick\nimport Nexus.UI\n"
                          "Window { width: 800; height: 600; visible: true; color: 'transparent'\n" +
                              content.toUtf8() + "}\n",
                          QUrl("qrc:/glass-test.qml"));
        scene.root.reset(component.create());
        auto *window = qobject_cast<QQuickWindow *>(scene.root.get());
        if (window == nullptr) {
            qWarning() << component.errorString();
            return scene;
        }
        scene.glass = window->findChild<QQuickItem *>("glass");
        scene.theme = scene.engine->singletonInstance<QObject *>("Nexus.UI", "Theme");
        if (scene.glass != nullptr && scene.theme != nullptr && isDrawnWithOpenGl(window)) {
            scene.theme->setProperty("reducedMotion", true);
            // Theme.Mode.Dark, so the result does not follow the machine.
            scene.theme->setProperty("mode", 2);
            scene.window = window;
        }
        return scene;
    }

    static void setColors(const Scene &scene, const QList<std::pair<const char *, const char *>> &colors)
    {
        auto *palette = scene.theme->property("colors").value<QObject *>();
        for (const auto &[role, color] : colors) {
            QVERIFY2(palette->setProperty(role, QColor(color)), role);
        }
    }

    static QImage filled(const QImage &like, QRgb color)
    {
        QImage image(like.size(), like.format());
        image.fill(QColor::fromRgba(color));
        return image;
    }

    /// Lets every running animation end.
    void settle()
    {
        for (int i = 0; i < 100; ++i) {
            m_clock.nextFrame();
            QCoreApplication::processEvents();
        }
    }

    QImage grab(const Scene &scene)
    {
        settle();
        return scene.window->grabWindow();
    }

    static void showPage(const Shell &shell, const QString &page)
    {
        QMetaObject::invokeMethod(shell.window, "showPage", Q_ARG(QString, page));
    }

    QTemporaryDir m_config;
    SteppedClock m_clock;
};

QTEST_MAIN(TestGlassRendering)
#include "tst_glassrendering.moc"
