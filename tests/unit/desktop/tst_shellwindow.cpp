#include "appearancesettings.h"

#include <QAccessible>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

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
        m_light = wallpaperBase("lightPalette");
        m_dark = wallpaperBase("darkPalette");
        QVERIFY(m_light.lightnessF() > 0.8F);
        QVERIFY(m_dark.lightnessF() < 0.2F);
        m_window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }

    void init()
    {
        m_settings->setReducedMotion(true);
        m_settings->setReducedTransparency(false);
        m_settings->setColorMode(AppearanceSettings::ColorMode::Dark);
        m_window->resize(1080, 720);
        showPage("home");
    }

    void shortcutsSwitchPages()
    {
        QCOMPARE(currentPage(), "home");
        QTest::keyClick(m_window, Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(currentPage(), "appearance");
        QCOMPARE(m_window->activeFocusItem()->property("text").toString(), "Appearance");
        QTest::keyClick(m_window, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(currentPage(), "system");
        QTest::keyClick(m_window, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(currentPage(), "home");
    }

    void navigationWorksFromKeyboard()
    {
        QQuickItem *home = findByText(m_window->findChild<QQuickItem *>("navigation"), "Home");
        QVERIFY(home != nullptr);
        home->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(m_window, Qt::Key_Down);
        QTest::keyClick(m_window, Qt::Key_Return);
        QCOMPARE(currentPage(), "appearance");
    }

    void rejectsUnknownPage()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unknown page"));
        showPage("missing");
        QCOMPARE(currentPage(), "home");
    }

    void switchChangesSettingAndFollowsIt_data()
    {
        QTest::addColumn<QByteArray>("name");
        QTest::newRow("motion") << QByteArray("reducedMotion");
        QTest::newRow("transparency") << QByteArray("reducedTransparency");
    }

    void switchChangesSettingAndFollowsIt()
    {
        QFETCH(QByteArray, name);
        m_settings->setProperty(name, true);
        showPage("appearance");
        auto *control = m_window->findChild<QQuickItem *>(name);
        QVERIFY(control != nullptr);
        const auto *theme = m_engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
        QCOMPARE(control->property("checked").toBool(), true);
        QCOMPARE(theme->property(name).toBool(), true);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, centre(control));
        QCOMPARE(m_settings->property(name).toBool(), false);
        QCOMPARE(theme->property(name).toBool(), false);
        // The binding must survive the click.
        m_settings->setProperty(name, true);
        QCOMPARE(control->property("checked").toBool(), true);
    }

    void pageChangeIsAnimated()
    {
        m_settings->setReducedMotion(false);
        const auto *stack = m_window->findChild<QQuickItem *>("pages");
        QVERIFY(stack != nullptr);
        const QQuickItem *home = visiblePage();
        showPage("appearance");
        QVERIFY(home->isVisible());
        QVERIFY2(!home->isEnabled(), "the old page must not react while it fades");
        const QQuickItem *entering = visiblePage();
        QVERIFY(entering != home && entering->isEnabled());
        // Turning back halfway must not leave a page faded or out of place.
        QTest::qWait(60);
        QVERIFY(!stack->property("settled").toBool());
        showPage("home");
        QTRY_VERIFY(stack->property("settled").toBool());
        QCOMPARE(visiblePage(), home);
        QVERIFY(home->isEnabled() && !entering->isVisible() && !entering->isEnabled());
        QCOMPARE(home->opacity(), 1.0);
        QCOMPARE(home->position(), QPointF(0, 0));
    }

    void reducedMotionChangesPagesAtOnce()
    {
        const QQuickItem *home = visiblePage();
        showPage("system");
        QVERIFY(!home->isVisible());
        QCOMPARE(visiblePage()->opacity(), 1.0);
        QCOMPARE(visiblePage()->position(), QPointF(0, 0));
    }

    void colorModeChangesSettingAndWindow()
    {
        showPage("appearance");
        QCOMPARE(m_window->color(), m_dark);
        auto *control = m_window->findChild<QQuickItem *>("colorMode");
        QVERIFY(control != nullptr);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, centre(control));
        QCOMPARE(m_settings->colorMode(), AppearanceSettings::ColorMode::Light);
        QCOMPARE(m_window->color(), m_light);
        m_settings->setColorMode(AppearanceSettings::ColorMode::Dark);
        QCOMPARE(control->property("currentValue").toInt(), 2);
        QCOMPARE(m_window->color(), m_dark);
    }

    void savedAppearanceAppliesOnRestart()
    {
        for (const auto &[mode, background] : {std::pair(AppearanceSettings::ColorMode::Light, m_light),
                                               std::pair(AppearanceSettings::ColorMode::Dark, m_dark)}) {
            m_settings->setColorMode(mode);
            m_settings->setReducedTransparency(true);
            QQmlApplicationEngine engine;
            engine.loadFromModule("Nexus.Shell", "Main");
            QCOMPARE(engine.rootObjects().size(), 1);
            const auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            QCOMPARE(window->color(), background);
            const auto *control = window->findChild<QQuickItem *>("reducedMotion");
            QCOMPARE(control->property("checked").toBool(), true);
            auto *theme = engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
            QCOMPARE(theme->property("durationFast").toInt(), 0);
            QCOMPARE(theme->property("reducedTransparency").toBool(), true);
        }
        m_window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }

    void hiddenPageGivesUpFocus()
    {
        showPage("appearance");
        auto *control = m_window->findChild<QQuickItem *>("reducedMotion");
        control->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(control->hasActiveFocus());
        QTest::keyClick(m_window, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(currentPage(), "home");
        QTest::keyClick(m_window, Qt::Key_Space);
        QCOMPARE(m_settings->reducedMotion(), true);
        QVERIFY(!control->hasActiveFocus());
        // Coming back must not leave the keyboard without a target either.
        QTest::keyClick(m_window, Qt::Key_Tab);
        QVERIFY(m_window->activeFocusItem() != nullptr);
        QVERIFY(m_window->activeFocusItem()->isVisible());
    }

    void keyboardReachesEverythingAtMinimumSize_data()
    {
        QTest::addColumn<QString>("page");
        for (const char *page : {"home", "appearance", "system"}) {
            QTest::newRow(page) << page;
        }
    }

    void keyboardReachesEverythingAtMinimumSize()
    {
        QFETCH(QString, page);
        m_window->resize(m_window->minimumSize());
        QTRY_COMPARE(m_window->size(), QSize(400, 420));
        showPage(page);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        QTest::qWait(50);
        auto *flickable = visiblePage();
        QVERIFY(flickable != nullptr);

        // Nothing is wider than the window or drawn outside its parent card.
        forEachVisibleItem(flickable, [&](const QQuickItem *item) {
            const QRectF area = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            QVERIFY2(area.left() >= 0 && area.right() <= m_window->width(), item->metaObject()->className());
            const QVariant paintedWidth = item->property("paintedWidth");
            QVERIFY2(!paintedWidth.isValid() || paintedWidth.toReal() <= item->width() + 1,
                     qPrintable(item->property("text").toString()));
        });

        // One Tab cycle visits every control and leads back to the start.
        QList<QQuickItem *> visited;
        for (int i = 0; i < 20; ++i) {
            QTest::keyClick(m_window, Qt::Key_Tab);
            QQuickItem *item = m_window->activeFocusItem();
            QVERIFY(item != nullptr);
            QVERIFY(item->isVisible());
            if (visited.contains(item)) {
                break;
            }
            visited.append(item);
            if (flickable->isAncestorOf(item)) {
                const QRectF area = item->mapRectToItem(flickable, QRectF(0, 0, item->width(), item->height()));
                QVERIFY(area.top() >= 0 && area.bottom() <= flickable->height());
            }
        }
        QCOMPARE(m_window->activeFocusItem(), visited.constFirst());

        const qreal end = flickable->property("contentHeight").toReal() - flickable->height();
        if (end > 0) {
            QVERIFY2(visited.contains(flickable), "a page that scrolls must accept keyboard focus");
            flickable->forceActiveFocus(Qt::TabFocusReason);
            for (int i = 0; i < 20; ++i) {
                QTest::keyClick(m_window, Qt::Key_PageDown);
            }
            QCOMPARE(flickable->property("contentY").toReal(), end);
        } else {
            QVERIFY(!visited.contains(flickable));
        }
    }

    void assistiveToolsCanOperateControls()
    {
        // Qt names controls only once an assistive tool is connected.
        QAccessible::setActive(true);
        QQuickItem *navigation = m_window->findChild<QQuickItem *>("navigation");
        QVERIFY(press(findByText(navigation, "Appearance"), QAccessible::PageTab, "Appearance"));
        QCOMPARE(currentPage(), "appearance");

        const QQuickItem *modes = m_window->findChild<QQuickItem *>("colorMode");
        QVERIFY(press(findByText(modes, "Light"), QAccessible::RadioButton, "Light"));
        QCOMPARE(m_settings->colorMode(), AppearanceSettings::ColorMode::Light);

        auto *motion = m_window->findChild<QQuickItem *>("reducedMotion");
        const QAccessibleInterface *state = QAccessible::queryAccessibleInterface(motion);
        QVERIFY(state->state().checkable && state->state().checked);
        QVERIFY(press(motion, QAccessible::CheckBox, "Reduce motion"));
        QCOMPARE(m_settings->reducedMotion(), false);
        QVERIFY(!state->state().checked);
        QVERIFY(press(motion, QAccessible::CheckBox, "Reduce motion", QAccessibleActionInterface::toggleAction()));
        QCOMPARE(m_settings->reducedMotion(), true);
    }

    void rendersPagesInBothModes_data()
    {
        QTest::addColumn<QString>("page");
        QTest::addColumn<AppearanceSettings::ColorMode>("mode");
        QTest::addColumn<QColor>("background");
        QTest::addColumn<QSize>("size");
        const QSize wide(1080, 720);
        const QSize narrow = m_window->minimumSize();
        for (const char *page : {"home", "appearance", "system"}) {
            QTest::addRow("%s-light", page) << page << AppearanceSettings::ColorMode::Light << m_light << wide;
            QTest::addRow("%s-dark", page) << page << AppearanceSettings::ColorMode::Dark << m_dark << wide;
            QTest::addRow("%s-narrow", page) << page << AppearanceSettings::ColorMode::Dark << m_dark << narrow;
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
        showPage(page);
        QTRY_COMPARE(m_window->size(), size);
        QTRY_COMPARE(m_window->color(), background);
        QTest::qWait(50);

        const QImage image = m_window->grabWindow();
        QVERIFY(!image.isNull());
        // A blank or unchanged page would still show the wallpaper, so the page
        // is compared with a picture of the wallpaper alone.
        const QRect pageArea = visiblePage()->mapRectToScene(QRectF(QPointF(), visiblePage()->size())).toRect();
        const QImage content = image.copy(pageArea).convertToFormat(QImage::Format_RGB32);
        visiblePage()->setOpacity(0);
        const QImage blank = m_window->grabWindow().copy(pageArea).convertToFormat(QImage::Format_RGB32);
        visiblePage()->setOpacity(1);
        QVERIFY(content != blank);
        const QString previous = std::exchange(m_previousPage, page);
        if (previous != page) {
            QVERIFY(content != m_previousContent);
        }
        m_previousContent = content;
        // The wallpaper reaches every corner in the colours of the mode.
        for (const QPoint corner : {QPoint(1, 1), QPoint(image.width() - 2, 1), QPoint(1, image.height() - 2),
                                    QPoint(image.width() - 2, image.height() - 2)}) {
            const QColor color = image.pixelColor(corner);
            QCOMPARE(color.alpha(), 255);
            const bool light = mode == AppearanceSettings::ColorMode::Light;
            QVERIFY2(light ? color.lightnessF() > 0.7F : color.lightnessF() < 0.35F, qPrintable(color.name()));
        }
        QVERIFY(image.save(QStringLiteral(SCREENSHOT_DIR "/%1.png").arg(QTest::currentDataTag())));
    }

private:
    static QPoint centre(const QQuickItem *item)
    {
        return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    }

    static void forEachVisibleItem(const QQuickItem *parent, const std::function<void(QQuickItem *)> &visit)
    {
        const QList<QQuickItem *> children = parent->childItems();
        for (QQuickItem *child : children) {
            if (child->isVisible()) {
                visit(child);
                forEachVisibleItem(child, visit);
            }
        }
    }

    static QQuickItem *findByText(const QQuickItem *parent, const QString &text)
    {
        QQuickItem *found = nullptr;
        forEachVisibleItem(parent, [&](QQuickItem *item) {
            if (found == nullptr && item->property("text").toString() == text) {
                found = item;
            }
        });
        return found;
    }

    /// Activates a control the way a screen reader does.
    static bool press(QQuickItem *item, QAccessible::Role role, const QString &name,
                      const QString &action = QAccessibleActionInterface::pressAction())
    {
        QAccessibleInterface *interface = QAccessible::queryAccessibleInterface(item);
        if (interface == nullptr || interface->role() != role || interface->text(QAccessible::Name) != name ||
            interface->actionInterface() == nullptr) {
            qWarning() << "no usable accessible interface for" << name << interface;
            return false;
        }
        const QStringList actions = interface->actionInterface()->actionNames();
        if (!actions.contains(action)) {
            qWarning() << name << "offers only" << actions;
            return false;
        }
        interface->actionInterface()->doAction(action);
        return true;
    }

    /// The page that is shown, found as the only visible item that scrolls.
    QQuickItem *visiblePage() const
    {
        QQuickItem *found = nullptr;
        forEachVisibleItem(m_window->contentItem(), [&](QQuickItem *item) {
            if (item->inherits("QQuickFlickable")) {
                found = item;
            }
        });
        return found;
    }

    /// Colour of the window behind the wallpaper in one palette.
    QColor wallpaperBase(const char *palette)
    {
        const auto *theme = m_engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
        return theme->property(palette).value<QObject *>()->property("wallpaperBase").value<QColor>();
    }

    void showPage(const QString &page) { QMetaObject::invokeMethod(m_window, "showPage", Q_ARG(QString, page)); }

    QString currentPage() const { return m_window->property("currentPage").toString(); }

    QTemporaryDir m_config;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
    AppearanceSettings *m_settings = nullptr;
    QColor m_light;
    QColor m_dark;
    QString m_previousPage;
    QImage m_previousContent;
};

QTEST_MAIN(TestShellWindow)
#include "tst_shellwindow.moc"
