#include "apptest.h"
#include "filesystems.h"
#include "fixture.h"
#include "foldercleaner.h"
#include "mockdisks.h"
#include "privatebus.h"
#include "storagemonitor.h"

#include <KIO/CopyJob>

#include <QSignalSpy>

#include <sys/mount.h>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

/// File systems, disks, the cache and the trash.
class TestStorage : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_bus.isValid());
        QDBusConnection connection = m_bus.connection(u"disks"_s);
        QVERIFY(m_bus.publish(connection, u"/org/freedesktop/UDisks2"_s, &m_disks));
        QVERIFY(connection.registerService(u"org.freedesktop.UDisks2"_s));
    }

    void leavesOutUnrealMounts()
    {
        const QList<FileSystem> mounts =
            parseMounts("20 1 0:20 / /proc rw - proc proc rw\n"
                        "21 1 0:21 / /dev/shm rw - tmpfs tmpfs rw\n"
                        "30 1 0:30 /@home /home rw,noatime shared:1 - btrfs /dev/nvme0n1p2 rw,subvol=/@home\n"
                        "31 1 0:30 /@ / rw,noatime shared:1 - btrfs /dev/nvme0n1p2 rw,subvol=/@\n"
                        "32 1 259:1 / /boot/efi rw - vfat /dev/nvme0n1p1 rw\n"
                        "33 1 7:0 / /snap/core/1 ro - squashfs /dev/loop0 ro\n"
                        "34 1 8:1 / /media/me/My\\040Disk\\134x ro,nosuid shared:5 master:1 - ext4 /dev/sda1 ro\n"
                        "35 1 8:17 /some/folder /srv/bind rw - ext4 /dev/sdb1 rw\n"
                        "36 1 0:50 / /mnt/server rw - nfs4 server:/data rw\n"
                        "37 1 0:51 / /var/lib/docker/overlay2/x/merged rw - overlay overlay rw\n"
                        "38 1 11:0 / /media/cd ro - iso9660 /dev/sr0 ro\n"
                        "broken line\n\n39 1 8:1 / /x rw -\n");
        QCOMPARE(mounts.size(), 3);
        // One entry for the disk, whatever the order of its subvolumes.
        QCOMPARE(mounts[0].mountPoint, u"/"_s);
        QCOMPARE(mounts[0].type, u"btrfs"_s);
        QCOMPARE(mounts[1].mountPoint, u"/boot/efi"_s);
        QCOMPARE(mounts[2].mountPoint, u"/media/me/My Disk\\x"_s);
        QVERIFY(mounts[2].readOnly);
        QVERIFY(!mounts[0].readOnly);
    }

    void readsThisComputer()
    {
        StorageMonitor storage;
        storage.setActive(true);
        QTRY_VERIFY(!storage.fileSystems().isEmpty());
        const QVariantMap first = storage.fileSystems().constFirst().toMap();
        QVERIFY(first[u"total"_s].toDouble() >= first[u"available"_s].toDouble());
    }

    void emptiesOnlyTheFolder()
    {
        const QTemporaryDir folder;
        const QString root = folder.path();
        QVERIFY(writeFixture(root, u"outside/keep"_s, "important"));
        QVERIFY(writeFixture(root, u"cache/a/b/file"_s, QByteArray(100000, 'x')));
        QVERIFY(writeFixture(root, u"cache/.hidden"_s, "x"));
        QVERIFY(QFile::link(root + "/outside"_L1, root + "/cache/link"_L1));
        QVERIFY(QFile::link(root + "/outside/keep"_L1, root + "/cache/a/link"_L1));
        QVERIFY(QFile::link(root + "/nowhere"_L1, root + "/cache/dangling"_L1));
        QCOMPARE(mkfifo(QFile::encodeName(root + "/cache/pipe"_L1).constData(), 0600), 0);

        const FolderResult measured = measureFolder(root + "/cache"_L1);
        QVERIFY(measured.valid);
        QVERIFY(measured.bytes >= 100000);
        QCOMPARE(measured.failures, 0);
        QVERIFY(QFile::exists(root + "/cache/a/b/file"_L1));

        const FolderResult emptied = emptyFolder(root + "/cache"_L1);
        QVERIFY(emptied.valid);
        QCOMPARE(emptied.failures, 0);
        QCOMPARE(emptied.bytes, measured.bytes);
        QVERIFY(
            QDir(root + "/cache"_L1).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot));
        QVERIFY(QFile::exists(root + "/outside/keep"_L1));

        // The folder itself is a link.
        QVERIFY(QFile::link(root + "/outside"_L1, root + "/linked"_L1));
        QVERIFY(!emptyFolder(root + "/linked"_L1).valid);
        QVERIFY(QFile::exists(root + "/outside/keep"_L1));
        QVERIFY(measureFolder(root + "/missing"_L1).valid);
    }

    /// A bind mount looks like any folder of the same disk.
    void staysOutOfBindMounts()
    {
        const QTemporaryDir folder;
        const QString root = folder.path();
        QVERIFY(writeFixture(root, u"outside/keep"_s, "important"));
        QVERIFY(writeFixture(root, u"cache/file"_s, "x"));
        QVERIFY(QDir().mkpath(root + "/cache/mounted"_L1));
        const QByteArray source = QFile::encodeName(root + "/outside"_L1);
        const QByteArray target = QFile::encodeName(root + "/cache/mounted"_L1);
        if (mount(source.constData(), target.constData(), nullptr, MS_BIND, nullptr) != 0) {
            QSKIP("Mounting needs a privileged container");
        }
        const FolderResult result = emptyFolder(root + "/cache"_L1);
        const bool kept = QFile::exists(root + "/outside/keep"_L1);
        QCOMPARE(umount2(target.constData(), MNT_DETACH), 0);
        QVERIFY(kept);
        QCOMPARE(result.failures, 1);
        QVERIFY(!QFile::exists(root + "/cache/file"_L1));
    }

    void refusesWrongCacheFolder()
    {
        const QTemporaryDir folder;
        const QString home = folder.path() + "/home"_L1;
        QVERIFY(QDir().mkpath(home + "/.cache"_L1));
        QVERIFY(QDir().mkpath(home + "/.config"_L1));
        const QStringList precious{home + "/.config"_L1, home + "/Documents"_L1};
        QVERIFY(QDir().mkpath(home + "/Documents/letters"_L1));
        QVERIFY(isSafeCache(home + "/.cache"_L1, home, precious));
        QVERIFY(!isSafeCache(home, home, precious));
        QVERIFY(!isSafeCache(home + "/.cache/.."_L1, home, precious));
        QVERIFY(!isSafeCache(home + "/.config"_L1, home, precious));
        QVERIFY(!isSafeCache(folder.path(), home, precious));
        QVERIFY(!isSafeCache(u"/"_s, home, precious));
        QVERIFY(!isSafeCache(QString(), home, precious));
        QVERIFY(QFile::link(home, folder.path() + "/link"_L1));
        QVERIFY(!isSafeCache(folder.path() + "/link"_L1, home, precious));
        QVERIFY(!isSafeCache(home + "/Documents/letters"_L1, home, precious));
        // Without a folder of their own, documents are in the home folder.
        QVERIFY(isSafeCache(home + "/.cache"_L1, home, {home}));
    }

    void cleansCache()
    {
        QVERIFY(writeFixture(m_home.path(), u"cache/app/data"_s, QByteArray(50000, 'x')));
        StorageMonitor storage;
        QCOMPARE(storage.cacheFolder(), m_home.path() + "/cache"_L1);
        // Not measured yet is not the same as unusable.
        QVERIFY(storage.cacheUsable());
        storage.measure();
        QTRY_VERIFY(storage.cacheSize() >= 50000);
        QVERIFY(storage.cacheUsable());
        QSignalSpy emptied(&storage, &StorageMonitor::cacheEmptied);
        storage.emptyCache();
        QVERIFY(storage.isCleaning());
        QTRY_COMPARE(emptied.count(), 1);
        QVERIFY(emptied.constFirst().at(0).toDouble() >= 50000);
        QCOMPARE(emptied.constFirst().at(1).toInt(), 0);
        QVERIFY(!QFile::exists(m_home.path() + "/cache/app"_L1));
    }

    void emptiesTrash()
    {
        QVERIFY(writeFixture(m_home.path(), u"old file.txt"_s, QByteArray(70000, 'x')));
        const QString file = m_home.path() + "/old file.txt"_L1;
        KIO::Job *job = KIO::trash(QUrl::fromLocalFile(file), KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
        QVERIFY(!QFile::exists(file));
        // Of a link only the link goes, not what it points to.
        QVERIFY(writeFixture(m_home.path(), u"outside/keep"_s, "important"));
        const QString link = m_home.path() + "/link"_L1;
        QVERIFY(QFile::link(m_home.path() + "/outside"_L1, link));
        job = KIO::trash(QUrl::fromLocalFile(link), KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));

        StorageMonitor storage;
        storage.measure();
        QTRY_VERIFY_WITH_TIMEOUT(storage.trashSize() >= 70000, 15000);
        QSignalSpy emptied(&storage, &StorageMonitor::trashEmptied);
        storage.emptyTrash();
        QTRY_COMPARE_WITH_TIMEOUT(emptied.count(), 1, 15000);
        QTRY_COMPARE_WITH_TIMEOUT(storage.trashSize(), 0.0, 15000);
        const QDir files(m_home.path() + "/data/Trash/files"_L1);
        QVERIFY(files.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot));
        QVERIFY(QFile::exists(m_home.path() + "/outside/keep"_L1));
    }

    void listsDisks()
    {
        StorageMonitor storage;
        QSignalSpy changed(&storage, &StorageMonitor::disksChanged);
        storage.readDisks();
        QTRY_COMPARE(changed.count(), 1);
        QVERIFY(storage.disksKnown());
        // The empty card reader and the manager are no disks.
        QCOMPARE(storage.disks().size(), 2);
        const QVariantMap old = storage.disks()[0].toMap();
        QCOMPARE(old[u"name"_s].toString(), u"Seagate ST2000DM008"_s);
        QVERIFY(old[u"failing"_s].toBool());
        QVERIFY(!old[u"solidState"_s].toBool());
        const QVariantMap ssd = storage.disks()[1].toMap();
        QCOMPARE(ssd[u"name"_s].toString(), u"Samsung SSD 990 PRO"_s);
        QVERIFY(ssd[u"solidState"_s].toBool());
        QVERIFY(!ssd[u"failing"_s].toBool());

        // Nothing old is shown while the service is gone.
        QDBusConnection connection(u"disks"_s);
        QVERIFY(connection.unregisterService(u"org.freedesktop.UDisks2"_s));
        QTRY_VERIFY(!storage.disksKnown());
        QVERIFY(storage.disks().isEmpty());
        QVERIFY(connection.registerService(u"org.freedesktop.UDisks2"_s));
        QTRY_COMPARE(storage.disks().size(), 2);
    }

private:
    apptest::TemporaryHome m_home;
    MockDisks m_disks;
    PrivateBus m_bus;
};

QTEST_GUILESS_MAIN(TestStorage)
#include "tst_storage.moc"
