#pragma once

#include "application.h"
#include "iconprovider.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>

#include <functional>
#include <memory>

/// Helpers for tests that load a real application window.
namespace apptest
{

/// A home of its own for the whole test, so no test reads or changes the
/// developer's files. Create it before anything reads a setting.
class TemporaryHome
{
public:
    TemporaryHome()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        for (const char *name : {"CONFIG", "DATA", "CACHE", "STATE"}) {
            const QString path = m_dir.filePath(QString::fromLatin1(name).toLower());
            QDir().mkpath(path);
            qputenv(QByteArray("XDG_") + name + "_HOME", path.toUtf8());
        }
        nexus::ensureIconTheme();
        // Pictures must not depend on the moment.
        QGuiApplication::styleHints()->setCursorFlashTime(0);
        // KDE only knows applications that are in a menu.
        QFile menu(m_dir.filePath(QStringLiteral("config/menus/applications.menu")));
        if (QDir().mkpath(m_dir.filePath(QStringLiteral("config/menus"))) && menu.open(QIODevice::WriteOnly)) {
            menu.write("<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>");
        }
    }
    [[nodiscard]] QString path() const { return m_dir.path(); }

private:
    QTemporaryDir m_dir;
};

/// Loads `Main` of a module and returns its window, or null.
inline QQuickWindow *loadWindow(QQmlApplicationEngine &engine, const char *module)
{
    engine.addImageProvider(QString::fromLatin1(IconProvider::Id), new IconProvider);
    engine.loadFromModule(module, "Main");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (window != nullptr) {
        window->requestActivate();
        if (!QTest::qWaitForWindowActive(window)) {
            return nullptr;
        }
    }
    return window;
}

/// First visible item below `root` for which `matches` is true.
inline QQuickItem *findItem(QQuickItem *root, const std::function<bool(QQuickItem *)> &matches)
{
    if (root == nullptr || !root->isVisible()) {
        return nullptr;
    }
    if (matches(root)) {
        return root;
    }
    const auto children = root->childItems();
    for (QQuickItem *child : children) {
        if (QQuickItem *found = findItem(child, matches)) {
            return found;
        }
    }
    return nullptr;
}

/// Also finds items made by a view or Repeater, which findChild() misses.
inline QQuickItem *findByName(QQuickWindow *window, const QString &objectName)
{
    return findItem(window->contentItem(), [&](QQuickItem *item) { return item->objectName() == objectName; });
}

inline QQuickItem *findByText(QQuickWindow *window, const QString &text)
{
    return findItem(window->contentItem(), [&](QQuickItem *item) { return item->property("text").toString() == text; });
}

inline void click(QQuickItem *item, Qt::MouseButton button = Qt::LeftButton)
{
    QTest::mouseClick(item->window(), button, {},
                      item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
}

/// Saves the window as SCREENSHOT_DIR/NAME.png for review by a person.
inline bool savePicture(QQuickWindow *window, const QString &directory, const QString &name)
{
    return QDir().mkpath(directory) && window->grabWindow().save(directory + u'/' + name + QStringLiteral(".png"));
}

} // namespace apptest
