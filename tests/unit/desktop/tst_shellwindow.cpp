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
        m_window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }

    void init()
    {
        m_settings->setReducedMotion(true);
        m_settings->setColorMode(AppearanceSettings::ColorMode::Dark);
        m_window->resize(1080, 720);
        showPage("home");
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
        showPage("missing");
        QCOMPARE(currentPage(), "home");
    }

    void switchChangesSettingAndFollowsIt()
    {
        showPage("appearance");
        auto *control = m_window->findChild<QQuickItem *>("reducedMotion");
        QVERIFY(control != nullptr);
        QCOMPARE(control->property("checked").toBool(), true);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, centre(control));
        QCOMPARE(m_settings->reducedMotion(), false);
        // The binding must survive the click.
        m_settings->setReducedMotion(true);
        QCOMPARE(control->property("checked").toBool(), true);
    }

    void colorModeChangesSettingAndWindow()
    {
        showPage("appearance");
        QCOMPARE(m_window->color(), QColor("#0f1416"));
        auto *control = m_window->findChild<QQuickItem *>("colorMode");
        QVERIFY(control != nullptr);
        QTest::mouseClick(m_window, Qt::LeftButton, {}, centre(control));
        QCOMPARE(m_settings->colorMode(), AppearanceSettings::ColorMode::Light);
        QCOMPARE(m_window->color(), QColor("#f3f5f6"));
        m_settings->setColorMode(AppearanceSettings::ColorMode::Dark);
        QCOMPARE(control->property("currentValue").toInt(), 2);
        QCOMPARE(m_window->color(), QColor("#0f1416"));
    }

    void savedAppearanceAppliesOnRestart()
    {
        for (const auto &[mode, background] : {std::pair(AppearanceSettings::ColorMode::Light, QColor("#f3f5f6")),
                                               std::pair(AppearanceSettings::ColorMode::Dark, QColor("#0f1416"))}) {
            m_settings->setColorMode(mode);
            QQmlApplicationEngine engine;
            engine.loadFromModule("Nexus.Shell", "Main");
            QCOMPARE(engine.rootObjects().size(), 1);
            const auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            QCOMPARE(window->color(), background);
            const auto *control = window->findChild<QQuickItem *>("reducedMotion");
            QCOMPARE(control->property("checked").toBool(), true);
            auto *theme = engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
            QCOMPARE(theme->property("durationFast").toInt(), 0);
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
        showPage(page);
        QTRY_COMPARE(m_window->size(), size);
        QTRY_COMPARE(m_window->color(), background);
        QTest::qWait(50);

        const QImage image = m_window->grabWindow();
        QVERIFY(!image.isNull());
        // A blank or unchanged page would still have the right background.
        const QRect pageArea = visiblePage()->mapRectToScene(QRectF(QPointF(), visiblePage()->size())).toRect();
        const QImage content = image.copy(pageArea).convertToFormat(QImage::Format_RGB32);
        QImage blank(content.size(), content.format());
        blank.fill(background);
        QVERIFY(content != blank);
        const QString previous = std::exchange(m_previousPage, page);
        if (previous != page) {
            QVERIFY(content != m_previousContent);
        }
        m_previousContent = content;
        QCOMPARE(image.pixelColor(image.width() - 2, image.height() - 2), background);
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

    void showPage(const QString &page) { QMetaObject::invokeMethod(m_window, "showPage", Q_ARG(QString, page)); }

    QString currentPage() const { return m_window->property("currentPage").toString(); }

    QTemporaryDir m_config;
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
    AppearanceSettings *m_settings = nullptr;
    QString m_previousPage;
    QImage m_previousContent;
};

QTEST_MAIN(TestShellWindow)
#include "tst_shellwindow.moc"
