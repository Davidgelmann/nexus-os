#pragma once

#include "apptest.h"
#include "filestest.h"
#include "foldermodel.h"
#include "launchrequest.h"
#include "navigation.h"

#include <QAbstractItemModel>
#include <QImage>
#include <QPainter>
#include <QSet>

#include <cmath>
#include <functional>
#include <tuple>

/// The real window on a temporary home folder, with helpers to use it by mouse
/// and keyboard. Base of the test classes, which call openWindow() first.
class FilesWindowTest : public QObject
{
protected:
    static constexpr int Documents = 13;

    /// Without `motion` nothing in the window has to be waited for.
    void openWindow(bool motion)
    {
        QVERIFY(m_bus.isRunning());
        QVERIFY(m_home.path().startsWith(QDir::tempPath()));
        QCOMPARE(QDir::homePath(), m_home.path());
        for (const char *name : {"Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"}) {
            QVERIFY(QDir(m_home.path()).mkpath(QString::fromLatin1(name)));
        }
        fillDocuments();
        LaunchRequest::instance().set({}, {QStringLiteral("Documents")}, m_home.path());
        filestest::makeDrives(m_home.path());
        m_theme = m_engine.singletonInstance<QObject *>("Nexus.UI", "Theme");
        QVERIFY(m_theme != nullptr);
        m_window = apptest::loadWindow(m_engine, "Nexus.Files");
        QVERIFY(m_window != nullptr);
        // The window has set it from the user's settings by now.
        m_theme->setProperty("reducedMotion", !motion);
        m_folder = m_window->findChild<FolderModel *>(QStringLiteral("folder"));
        m_navigation = m_window->findChild<Navigation *>(QStringLiteral("navigation"));
        m_operations = m_window->findChild<FileOperations *>(QStringLiteral("operations"));
        QVERIFY(m_folder != nullptr && m_navigation != nullptr && m_operations != nullptr);
    }

    [[nodiscard]] QString home(const QString &name) const { return m_home.path() + u'/' + name; }
    [[nodiscard]] QString document(const QString &name) const { return home(QStringLiteral("Documents/") + name); }

    void show(const QUrl &url)
    {
        m_navigation->open(url);
        settle();
    }
    void showFolder(const QString &name) { show(filestest::url(home(name))); }

    [[nodiscard]] QQuickItem *find(const QString &name) const { return apptest::findByName(m_window, name); }
    /// An item that must be there. Ends the program if it is not.
    [[nodiscard]] QQuickItem *item(const QString &name) const
    {
        QQuickItem *found = find(name);
        if (found == nullptr) {
            qFatal("There is no visible item %s", qPrintable(name));
        }
        return found;
    }
    [[nodiscard]] QString nameAt(int row) const
    {
        return m_folder->data(m_folder->index(row, 0), FolderModel::NameRole).toString();
    }
    [[nodiscard]] int row(const QString &name) const
    {
        for (int row = 0; row < m_folder->count(); ++row) {
            if (nameAt(row) == name) {
                return row;
            }
        }
        return -1;
    }
    [[nodiscard]] QQuickItem *file(const QString &name) const
    {
        return item(QStringLiteral("file-") + QString::number(row(name)));
    }
    static QPoint centre(const QQuickItem *item)
    {
        return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    }

    void key(Qt::Key key, Qt::KeyboardModifiers modifiers = {}) const { QTest::keyClick(m_window, key, modifiers); }
    void type(const QString &text) const { m_window->activeFocusItem()->setProperty("text", text); }
    void clickWith(QQuickItem *target, Qt::KeyboardModifiers modifiers) const
    {
        QTest::mouseClick(m_window, Qt::LeftButton, modifiers, centre(target));
    }
    void focusView() const { item(QStringLiteral("view"))->forceActiveFocus(); }

    /// Clicks an entry of the menu that is open or about to open.
    void choose(const QString &entry) const
    {
        QTRY_VERIFY(apptest::findByText(m_window, entry) != nullptr);
        waitUntilStill();
        apptest::click(apptest::findByText(m_window, entry));
    }
    void openContextEntry(QQuickItem *target, const QString &entry) const
    {
        QTest::mouseClick(m_window, Qt::RightButton, {}, centre(target));
        choose(entry);
    }
    void waitForDialog(const char *name) const
    {
        auto *dialog = m_window->findChild<QQuickItem *>(QString::fromLatin1(name));
        QVERIFY(dialog != nullptr);
        QTRY_VERIFY(dialog->property("open").toBool());
        QTRY_COMPARE(dialog->opacity(), 1.0);
    }
    void waitForNoDialog() const
    {
        QTRY_VERIFY(!m_window->property("modal").toBool());
        waitUntilStill();
    }

    /// Not with QTRY_VERIFY. That asks again after a success, when a thumbnail
    /// may have arrived, and reports the second answer as a timeout.
    void waitUntilStill() const
    {
        // Several test programs share the processor, so this may take a while.
        QVERIFY(QTest::qWaitFor([this] { return isStill(); }, 20000));
    }

    /// Two frames look the same.
    [[nodiscard]] bool isStill() const
    {
        const QImage before = m_window->grabWindow();
        QTest::qWait(m_theme->property("reducedMotion").toBool() ? 1 : 40);
        return m_window->grabWindow() == before;
    }

    /// Waits until the folder is loaded and shown.
    void settle() const
    {
        QTRY_VERIFY(!m_folder->loading());
        QTRY_COMPARE(misplaced(), QString());
    }

    /// The first file that the view does not show in the place that a click on
    /// it stands for, or an empty text. Files out of sight are not looked at.
    [[nodiscard]] QString misplaced() const
    {
        const QQuickItem *view = item(QStringLiteral("view"));
        const bool grid = view->property("grid").toBool();
        QQuickItem *list = find(grid ? QStringLiteral("gridView") : QStringLiteral("listView"));
        if (list == nullptr) {
            return QStringLiteral("no view");
        }
        auto *content = list->property("contentItem").value<QQuickItem *>();
        const int columns = view->property("columns").toInt();
        const qreal width = grid ? list->property("cellWidth").toReal() : list->width();
        const qreal height = grid ? list->property("cellHeight").toReal() : list->property("rowHeight").toReal();
        QSet<int> seen;
        QString problem;
        const std::function<void(QQuickItem *)> visit = [&](QQuickItem *candidate) {
            if (!candidate->isVisible() || candidate->opacity() < 1.0) {
                return;
            }
            const QString name = candidate->objectName();
            if (name.startsWith(QLatin1String("file-"))) {
                const int index = name.mid(5).toInt();
                const QRectF place = candidate->mapRectToItem(content, candidate->boundingRect());
                const QRectF cell((index % columns) * width, (index / columns) * height, width, height);
                if (seen.contains(index) || candidate->property("name").toString() != nameAt(index) ||
                    !cell.adjusted(-1, -1, 1, 1).contains(place)) {
                    problem = name + u' ' + candidate->property("name").toString();
                }
                seen.insert(index);
                return;
            }
            const auto children = candidate->childItems();
            for (QQuickItem *child : children) {
                visit(child);
            }
        };
        visit(content);
        const int lines = static_cast<int>(list->height() / height);
        const int first = static_cast<int>(std::ceil(list->property("contentY").toReal() / height)) * columns;
        for (int index = first; index < std::min(m_folder->count(), first + lines * columns); ++index) {
            if (!seen.contains(index)) {
                problem = QStringLiteral("missing ") + nameAt(index);
            }
        }
        return problem;
    }

    apptest::TemporaryHome m_home;
    filestest::PrivateBus m_bus;
    QQmlApplicationEngine m_engine;
    QObject *m_theme = nullptr;
    QQuickWindow *m_window = nullptr;
    FolderModel *m_folder = nullptr;
    Navigation *m_navigation = nullptr;
    FileOperations *m_operations = nullptr;

private:
    void fillDocuments()
    {
        using filestest::write;
        QVERIFY(QDir().mkpath(document(QStringLiteral("Projects"))));
        write(document(QStringLiteral("Budget.ods")), QByteArray(48000, 'x'));
        write(document(QStringLiteral("Letter.odt")), "Dear");
        write(document(QStringLiteral("Chapter 2.txt")), "two");
        write(document(QStringLiteral("Chapter 10.txt")), "ten");
        write(document(QStringLiteral("Notes.md")), "# Notes");
        write(document(QStringLiteral("Song.mp3")), QByteArray(3200000, 'x'));
        write(document(QStringLiteral("Film.mkv")), QByteArray(64, 'x'));
        write(document(QStringLiteral("backup.tar.gz")), QByteArray(900, 'x'));
        write(document(QStringLiteral("A very long file name that does not fit into two lines of the grid view.pdf")),
              "%PDF-1.4");
        write(document(QStringLiteral(".secret")), "x");
        for (const auto &[name, top, bottom] : {std::tuple(QStringLiteral("Beach.png"), 0xff7ec8e3, 0xfff5deb3),
                                                std::tuple(QStringLiteral("Forest.png"), 0xffa8e6a1, 0xff1b5e20)}) {
            QImage image(640, 420, QImage::Format_RGB32);
            QPainter painter(&image);
            QLinearGradient gradient(0, 0, 0, 420);
            gradient.setColorAt(0, QColor(top));
            gradient.setColorAt(1, QColor(bottom));
            painter.fillRect(image.rect(), gradient);
            painter.end();
            QVERIFY(image.save(document(name)));
        }
        QVERIFY(QFile::link(document(QStringLiteral("Letter.odt")), document(QStringLiteral("Shortcut to letter"))));
    }
};
