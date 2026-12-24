#include "apptest.h"
#include "fileclipboard.h"
#include "fileproperties.h"
#include "filestest.h"
#include "foldermodel.h"
#include "navigation.h"
#include "placesmodel.h"
#include "thumbnailer.h"

#include <Solid/Device>
#include <Solid/StorageAccess>

#include <QAbstractItemModelTester>
#include <QElapsedTimer>
#include <QMimeData>
#include <QSignalSpy>

#include <memory>

using namespace Qt::StringLiterals;
using namespace filestest;

/// Models behind the window: folder, places, clipboard, path and properties.
class TestFileModels : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.path().startsWith(QDir::tempPath()));
        makeDrives(m_home.path());
    }

    void sortsAndKeepsSelection()
    {
        const QTemporaryDir folder;
        write(folder.filePath(u"b10"_s), "1");
        write(folder.filePath(u"b9"_s), "333");
        write(folder.filePath(u"A"_s), "22");
        QVERIFY(QDir(folder.path()).mkpath(u"z folder"_s));
        FolderModel model;
        const QAbstractItemModelTester tester(&model);
        model.setUrl(url(folder.path()));
        QTRY_VERIFY(!model.loading());
        QCOMPARE(list(model), (QStringList{u"z folder"_s, u"A"_s, u"b9"_s, u"b10"_s}));
        model.select(2);
        model.setSortKey(FolderModel::SortKey::Size);
        QCOMPARE(list(model), (QStringList{u"z folder"_s, u"b10"_s, u"A"_s, u"b9"_s}));
        QCOMPARE(model.selectedUrls(), QList<QUrl>{url(folder.filePath(u"b9"_s))});
        model.setDescending(true);
        QCOMPARE(list(model), (QStringList{u"z folder"_s, u"b9"_s, u"A"_s, u"b10"_s}));

        // The filter takes what it hides out of the selection for good.
        model.selectAll();
        model.setFilter(u"B"_s);
        QCOMPARE(model.selectedCount(), 2);
        model.setFilter({});
        QCOMPARE(model.selectedCount(), 2);
        QCOMPARE(model.selectedUrls().size(), 2);

        // A removed file leaves the selection too.
        QVERIFY(QFile::remove(folder.filePath(u"b9"_s)));
        QTRY_COMPARE(model.selectedCount(), 1);
    }

    /// KIO compares the time of a folder in whole seconds, and does not see the
    /// second of two changes within one.
    void noticesQuickChanges()
    {
        const QTemporaryDir folder;
        FolderModel model;
        model.setUrl(url(folder.path()));
        QTRY_VERIFY(!model.loading());
        for (int round = 0; round < 3; ++round) {
            write(folder.filePath(u"brief"_s), "x");
            QTRY_COMPARE(list(model), QStringList{u"brief"_s});
            QVERIFY(QFile::remove(folder.filePath(u"brief"_s)));
            QTRY_COMPARE(model.count(), 0);
        }
    }

    void reportsMissingFolder()
    {
        FolderModel model;
        model.setUrl(url(m_home.path() + "/not-there"_L1));
        QTRY_VERIFY(!model.error().isEmpty());
        QCOMPARE(model.count(), 0);
    }

    void listsManyFiles()
    {
        const QTemporaryDir folder;
        constexpr int Files = 5000;
        for (int number = 0; number < Files; ++number) {
            write(folder.filePath(u"file %1.txt"_s.arg((number * 7919) % Files)), "x");
        }
        FolderModel model;
        QElapsedTimer timer;
        timer.start();
        model.setUrl(url(folder.path()));
        QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 20000);
        QCOMPARE(model.count(), Files);
        QCOMPARE(list(model).at(2), u"file 2.txt"_s);
        qInfo() << "Listed" << Files << "files in" << timer.restart() << "ms";
        model.selectAll();
        QCOMPARE(model.selectedCount(), Files);
        qInfo() << "Selected them in" << timer.elapsed() << "ms";
    }

    void clipboardWorksWithOthers()
    {
        const QList<QUrl> urls{url(u"/a/100% one\ntwo"_s), url(u"/a/b c"_s)};
        for (const bool cut : {false, true}) {
            const std::unique_ptr<QMimeData> data(FileClipboard::makeData(urls, cut));
            bool readCut = !cut;
            QCOMPARE(FileClipboard::readData(data.get(), readCut), urls);
            QCOMPARE(readCut, cut);
            QCOMPARE(data->data(u"application/x-kde-cutselection"_s), cut ? "1" : "0");
        }
        QMimeData gnome;
        gnome.setUrls(urls);
        gnome.setData(u"x-special/gnome-copied-files"_s, "cut\nfile:///a/b%20c");
        bool cut = false;
        QCOMPARE(FileClipboard::readData(&gnome, cut), urls);
        QVERIFY(cut);
        QMimeData web;
        web.setUrls({QUrl(u"https://example.org/"_s)});
        QVERIFY(FileClipboard::readData(&web, cut).isEmpty());
        QVERIFY(!cut);
    }

    void navigationReadsText()
    {
        QVERIFY(QDir(m_home.path()).mkpath(u"50% off"_s));
        write(m_home.path() + "/50% off/file"_L1, "x");
        Navigation navigation;
        const QSignalSpy failures(&navigation, &Navigation::failed);
        const QSignalSpy focus(&navigation, &Navigation::focusRequested);
        QVERIFY(navigation.openText(u"50% off"_s, m_home.path()));
        QCOMPARE(navigation.location(), m_home.path() + "/50% off"_L1);
        navigation.home();
        QVERIFY(navigation.openText(url(m_home.path() + "/50% off"_L1).toString(QUrl::FullyEncoded), u"/"_s));
        QCOMPARE(navigation.location(), m_home.path() + "/50% off"_L1);
        navigation.home();
        // A file opens the folder around it.
        QVERIFY(navigation.openText(u"~/50% off/file"_s, u"/"_s));
        QCOMPARE(navigation.location(), m_home.path() + "/50% off"_L1);
        QCOMPARE(focus.last().constFirst().toUrl(), url(m_home.path() + "/50% off/file"_L1));
        QVERIFY(navigation.openText(u"trash:"_s, u"/"_s));
        QVERIFY(navigation.atTrashRoot());
        QVERIFY(!navigation.canGoUp());
        QVERIFY(!navigation.openText(u"nowhere"_s, m_home.path()));
        QVERIFY(!navigation.openText(u"file://server/share"_s, u"/"_s));
        QCOMPARE(failures.count(), 2);
    }

    void showsDrives()
    {
        QVERIFY(QDir(m_home.path()).mkpath(u"Music"_s));
        PlacesModel places;
        const QAbstractItemModelTester tester(&places);
        int stick = -1;
        for (int row = 0; row < places.count(); ++row) {
            if (places.data(places.index(row), PlacesModel::DriveRole).toBool()) {
                QCOMPARE(stick, -1);
                stick = row;
            }
        }
        QVERIFY(stick > 0);
        QVERIFY(places.data(places.index(stick), PlacesModel::FirstDriveRole).toBool());
        QVERIFY(places.data(places.index(stick), PlacesModel::MountedRole).toBool());
        QCOMPARE(places.rowForUrl(url(stickPath() + "/photos"_L1)), stick);
        QCOMPARE(places.rowForUrl(url(m_home.path() + "/other"_L1)), 0);
        QCOMPARE(places.rowForUrl(QUrl(u"trash:/0-x"_s)), stick - 1);

        const QSignalSpy left(&places, &PlacesModel::aboutToEject);
        const QSignalSpy ejected(&places, &PlacesModel::ejected);
        const QSignalSpy opened(&places, &PlacesModel::opened);
        const auto is = [&places, stick](int role) { return places.data(places.index(stick), role).toBool(); };
        // The made up drive changes its state, but does not report the end of
        // the work as a real one does.
        const Solid::Device device(u"/org/kde/solid/fakehw/volume"_s);
        auto *access = const_cast<Solid::StorageAccess *>(device.as<Solid::StorageAccess>());
        QVERIFY(access != nullptr);
        places.eject(stick);
        QCOMPARE(left.count(), 1);
        QVERIFY(is(PlacesModel::BusyRole));
        QCOMPARE(ejected.count(), 0);
        Q_EMIT access->teardownDone(Solid::NoError, {}, device.udi());
        QCOMPARE(ejected.count(), 1);
        QVERIFY(!is(PlacesModel::BusyRole));
        QVERIFY(!is(PlacesModel::MountedRole));

        places.open(stick);
        QVERIFY(is(PlacesModel::BusyRole));
        QCOMPARE(opened.count(), 0);
        Q_EMIT access->setupDone(Solid::NoError, {}, device.udi());
        QCOMPARE(opened.count(), 1);
        QCOMPARE(opened.constFirst().constFirst().toUrl(), url(stickPath()));

        const QSignalSpy failed(&places, &PlacesModel::failed);
        places.eject(stick);
        Q_EMIT access->teardownDone(Solid::DeviceBusy, {}, device.udi());
        QCOMPARE(failed.count(), 1);
        QCOMPARE(ejected.count(), 1);
    }

    void leavesOutSystemMounts()
    {
        for (const QString &path : {u"/"_s, u"/boot/efi"_s, u"/home"_s, u"/var/lib/x"_s}) {
            QVERIFY(!PlacesModel::isUserMount(path));
        }
        for (const QString &path : {u"/media/me/STICK"_s, u"/run/media/me/STICK"_s, u"/mnt/data"_s, u"/bootleg"_s}) {
            QVERIFY(PlacesModel::isUserMount(path));
        }
    }

    void countsFolderSize()
    {
        const QTemporaryDir folder;
        write(folder.filePath(u"a/one"_s), QByteArray(300000, 'x'));
        write(folder.filePath(u"a/deep/two"_s), QByteArray(300000, 'x'));
        FileProperties properties;
        properties.setUrls({url(folder.filePath(u"a"_s))});
        QVERIFY(properties.counting());
        QTRY_VERIFY(!properties.counting());
        QVERIFY2(properties.sizeText().endsWith(u"in 2 files"_s), qPrintable(properties.sizeText()));
        QCOMPARE(FileProperties::accessText(6, false), u"Read and write"_s);
        QCOMPARE(FileProperties::accessText(5, false), u"Read, run"_s);
        QCOMPARE(FileProperties::accessText(0, true), u"No access"_s);
    }

    void makesThumbnails()
    {
        const QTemporaryDir folder;
        QImage picture(800, 400, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(folder.filePath(u"p.png"_s)));
        write(folder.filePath(u"broken.png"_s), "not a picture");
        const QSignalSpy ready(&Thumbnailer::instance(), &Thumbnailer::ready);
        Thumbnailer::instance().request(url(folder.filePath(u"broken.png"_s)), u"1"_s, this);
        Thumbnailer::instance().request(url(folder.filePath(u"p.png"_s)), u"1"_s, this);
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 10000);
        const auto image = ready.constFirst().at(2).value<QImage>();
        QCOMPARE(image.size(), QSize(Thumbnailer::Size, Thumbnailer::Size / 2));
        QVERIFY(!Thumbnailer::instance().cached(url(folder.filePath(u"p.png"_s)), u"1"_s).isNull());
    }

private:
    static QStringList list(const FolderModel &model)
    {
        QStringList names;
        for (int row = 0; row < model.count(); ++row) {
            names += model.data(model.index(row, 0), FolderModel::NameRole).toString();
        }
        return names;
    }

    const apptest::TemporaryHome m_home;
    const PrivateBus m_bus;
};

QTEST_MAIN(TestFileModels)
#include "tst_filemodels.moc"
