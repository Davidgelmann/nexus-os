#include "apptest.h"
#include "catalogue.h"
#include "fixtures.h"

using namespace Qt::StringLiterals;

namespace
{

const Entry *find(const CatalogueData &data, const QString &key)
{
    for (const Entry &entry : data.entries) {
        if (entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

} // namespace

/// Reads real AppStream files, written for the tests.
class TestCatalogue : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void mergesSourcesById()
    {
        const QTemporaryDir folder;
        Catalogue catalogue({.directory = fixtures::catalogueFolder(folder.path(), true), .flatpak = false});
        const CatalogueData data = catalogue.load().result();
        QVERIFY2(data.error.isEmpty(), qPrintable(data.error));

        const Entry *kate = find(data, u"org.kde.kate"_s);
        QVERIFY(kate != nullptr);
        QCOMPARE(kate->name, u"Kate"_s);
        QCOMPARE(kate->offers.size(), 2);
        QCOMPARE(kate->offer(UbuntuSourceId)->handle, u"kate"_s);
        QCOMPARE(kate->offer(FlatpakSourceId)->handle, u"org.kde.kate"_s);
        QCOMPARE(kate->offer(FlatpakSourceId)->version, u"25.08.3"_s);
        // Not the development release of 2099.
        QCOMPARE(kate->released.date(), QDate(2025, 11, 6));

        // 14 from Ubuntu, 3 only from Flathub.
        QCOMPARE(data.entries.size(), 17);
        QVERIFY(find(data, u"org.kde.kdenlive"_s) != nullptr);
        QVERIFY(find(data, u"org.example.NoPackage"_s) == nullptr);
        QVERIFY(find(data, u"org.example.Font"_s) == nullptr);
    }

    void countsCategories()
    {
        const QTemporaryDir folder;
        Catalogue catalogue({.directory = fixtures::catalogueFolder(folder.path(), true), .flatpak = false});
        const CatalogueData data = catalogue.load().result();
        QVERIFY(data.categories.size() > 4);
        for (const CategoryInfo &category : data.categories) {
            qInfo() << category.id << category.name << category.icon << category.count;
            QVERIFY(category.count > 0);
            QVERIFY(!category.name.isEmpty());
            const auto members = std::count_if(data.entries.cbegin(), data.entries.cend(), [&](const Entry &entry) {
                return entry.categories.contains(category.id);
            });
            QCOMPARE(category.count, int(members));
        }
    }

    void readsFlatpakRemotes()
    {
        QVERIFY(fixtures::installFlathub(m_home.path()));
        Catalogue catalogue;
        const CatalogueData data = catalogue.load().result();
        const Entry *digikam = find(data, u"org.kde.digikam"_s);
        QVERIFY(digikam != nullptr);
        QCOMPARE(digikam->offers.size(), 1);
        QCOMPARE(digikam->offers.first().source, QString(FlatpakSourceId));
    }

    void readsTexts()
    {
        const QTemporaryDir folder;
        Catalogue catalogue({.directory = fixtures::catalogueFolder(folder.path(), true), .flatpak = false});
        QVERIFY(catalogue.texts(u"org.kde.kate"_s, UbuntuSourceId).result().name.isEmpty());
        catalogue.load().waitForFinished();

        const EntryTexts ubuntu = catalogue.texts(u"org.kde.kate"_s, UbuntuSourceId).result();
        QCOMPARE(ubuntu.license, u"LGPL-2.0-or-later"_s);
        QCOMPARE(ubuntu.developer, u"KDE"_s);
        QCOMPARE(ubuntu.homepage, u"https://kate-editor.example/about"_s);
        QVERIFY(ubuntu.version.isEmpty());
        QCOMPARE(ubuntu.description.size(), 5);
        // The third picture has no https address.
        QCOMPARE(ubuntu.screenshots.size(), 2);
        QCOMPARE(ubuntu.screenshots.first().toMap().value(u"caption"_s).toString(), u"Editing with a file list"_s);

        const EntryTexts flatpak = catalogue.texts(u"org.kde.kate"_s, FlatpakSourceId).result();
        QCOMPARE(flatpak.license, u"GPL-2.0-or-later"_s);
        QCOMPARE(flatpak.version, u"25.08.3"_s);
        // Flathub's file has no description, so the other one is used.
        QCOMPARE(flatpak.description.size(), 5);

        QVERIFY(catalogue.texts(u"org.example.Missing"_s, UbuntuSourceId).result().name.isEmpty());
        QVERIFY(!catalogue.texts(u"org.kde.kdenlive"_s, UbuntuSourceId).result().name.isEmpty());
    }

    void searches()
    {
        const QTemporaryDir folder;
        Catalogue catalogue({.directory = fixtures::catalogueFolder(folder.path(), true), .flatpak = false});
        QVERIFY(catalogue.search(u"kate"_s).result().isEmpty());
        catalogue.load().waitForFinished();
        QVERIFY(catalogue.search(u"editor"_s).result().contains(u"org.kde.kate"_s));
        QVERIFY(catalogue.search(u"puzzle"_s).result().contains(u"org.kde.katomic"_s));
        QCOMPARE(catalogue.search(u"kate"_s).result().count(u"org.kde.kate"_s), 1);
        QVERIFY(catalogue.search(u"xyzzy"_s).result().isEmpty());
    }

    void isEmptyOnFreshSystem()
    {
        const QTemporaryDir folder;
        Catalogue catalogue({.directory = folder.path(), .flatpak = false});
        const CatalogueData data = catalogue.load().result();
        QVERIFY(data.entries.isEmpty());
        QVERIFY(data.categories.isEmpty());
    }

private:
    const apptest::TemporaryHome m_home;
};

QTEST_MAIN(TestCatalogue)
#include "tst_catalogue.moc"
