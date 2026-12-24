#include "applistmodel.h"
#include "launcheractions.h"
#include "searchmodel.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <ctime>
#include <limits>

using nexus::SearchQuery;
using nexus::SearchTerms;

namespace
{

AppEntry app(const QString &id, const QString &name, const QString &genericName = {},
             const QStringList &categories = {}, const QStringList &keywords = {})
{
    AppEntry entry;
    entry.id = id;
    entry.name = name;
    entry.genericName = genericName;
    entry.categories = categories;
    entry.keywords = keywords;
    entry.prepare();
    return entry;
}

SearchQuery::Rank rank(const QString &query, const QString &name, const QStringList &keywords = {})
{
    return SearchQuery(query).rank(SearchTerms::from(name, keywords));
}

} // namespace

class TestSearch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_directory = std::make_unique<QTemporaryDir>();
        m_catalog = std::make_unique<AppCatalog>(m_directory->filePath("usage.json"), nullptr);
    }

    void ranks_data()
    {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QStringList>("keywords");
        QTest::addColumn<int>("rank");
        const QStringList none;
        QTest::newRow("exact") << "files" << "Files" << none << int(SearchQuery::NameExact);
        QTest::newRow("start") << "fire" << "Firefox" << none << int(SearchQuery::NameStart);
        QTest::newRow("word") << "studio" << "Visual Studio Code" << none << int(SearchQuery::WordStart);
        QTest::newRow("capital inside") << "office" << "LibreOffice" << none << int(SearchQuery::WordStart);
        QTest::newRow("acronym") << "vsc" << "Visual Studio Code" << none << int(SearchQuery::Acronym);
        QTest::newRow("inside") << "fox" << "Firefox" << none << int(SearchQuery::NamePart);
        QTest::newRow("keyword") << "browser" << "Firefox" << QStringList{"Browser"} << int(SearchQuery::KeywordExact);
        QTest::newRow("keyword start") << "brow" << "Firefox" << QStringList{"Web Browser"}
                                       << int(SearchQuery::KeywordStart);
        QTest::newRow("accents") << "cafe" << QStringLiteral("Caf\u00e9") << none << int(SearchQuery::NameExact);
        QTest::newRow("typed accents") << QStringLiteral("\u00c9DITEUR") << "Editeur" << none
                                       << int(SearchQuery::NameExact);
        QTest::newRow("swapped letters") << "friefox" << "Firefox" << none << int(SearchQuery::NameTypo);
        QTest::newRow("typo while typing") << "calemd" << "Calendar" << none << int(SearchQuery::NameTypo);
        QTest::newRow("two typos in a long word")
            << "thundrebrid" << "Thunderbird" << none << int(SearchQuery::NameTypo);
        QTest::newRow("any order") << "code visual" << "Visual Studio Code" << none << int(SearchQuery::WordStart);
        QTest::newRow("name and keyword")
            << "fire web" << "Firefox" << QStringList{"Web Browser"} << int(SearchQuery::KeywordStart);
        QTest::newRow("one word does not fit") << "fire zebra" << "Firefox" << none << int(SearchQuery::None);
        QTest::newRow("short words have no typos") << "fir" << "Far" << none << int(SearchQuery::None);
        QTest::newRow("other") << "zebra" << "Firefox" << none << int(SearchQuery::None);
        QTest::newRow("only spaces") << "   " << "Firefox" << none << int(SearchQuery::None);
    }

    void ranks()
    {
        QFETCH(QString, query);
        QFETCH(QString, name);
        QFETCH(QStringList, keywords);
        QTEST(int(rank(query, name, keywords)), "rank");
    }

    void survivesHostileText()
    {
        const QString endless(100000, u'a');
        QCOMPARE(rank(endless, "Firefox"), SearchQuery::None);
        QCOMPARE(rank("abcd", QString(100000, u'\u0301')), SearchQuery::None);
        rank(QString(QChar(0xd800)) + "abc", QString(QChar(0xdc00)) + "abc");
    }

    void usageBreaksTiesOnly()
    {
        m_catalog->setApplications({app("client", "Foot Client"), app("foot", "Foot"), app("tool", "Barefoot")});
        SearchModel model;
        model.setCatalog(m_catalog.get());
        model.setQuery("foo");
        QCOMPARE(targets(model), QStringList({"foot", "client", "tool", "foo"}));

        m_catalog->recordLaunch("tool");
        m_catalog->recordLaunch("client");
        model.setQuery("fo");
        QCOMPARE(targets(model), QStringList({"client", "foot", "tool", "fo"}));
    }

    void typosOnlyWithoutBetterNames()
    {
        m_catalog->setApplications({app("text", "Text"), app("test", "Test")});
        SearchModel model;
        model.setCatalog(m_catalog.get());
        model.setQuery("test");
        QCOMPARE(targets(model), QStringList({"test", "test"}));
        model.setQuery("texr");
        QCOMPARE(targets(model), QStringList({"text", "texr"}));
    }

    void webSearchIsLastAndNeverTheBest()
    {
        m_catalog->setApplications({app("foot", "Foot")});
        SettingsModule module{.id = "kcm_kscreen", .name = "Display", .comment = {}, .icon = {}, .terms = {}};
        module.terms = SearchTerms::from(module.name, {"footage"});
        m_catalog->setSettingsModules({module});
        SearchModel model;
        QAbstractItemModelTester tester(&model);
        model.setCatalog(m_catalog.get());
        QCOMPARE(model.count(), 0);
        QCOMPARE(model.bestRow(), -1);

        model.setQuery("foot");
        QCOMPARE(kinds(model), QList<int>({SearchModel::Application, SearchModel::Setting, SearchModel::WebSearch}));
        QCOMPARE(model.bestRow(), 0);
        model.setQuery("2*21");
        QCOMPARE(kinds(model), QList<int>({SearchModel::Calculation, SearchModel::WebSearch}));
        QCOMPARE(targets(model).constFirst(), "42");
        model.setQuery("nothing fits");
        QCOMPARE(kinds(model), QList<int>({SearchModel::WebSearch}));
        QCOMPARE(model.bestRow(), -1);
        model.setQuery("");
        QCOMPARE(model.count(), 0);
    }

    void changesKeepTheModelConsistent()
    {
        QList<AppEntry> apps;
        for (const char *name : {"Alpha", "Alpine", "Pineal", "Lapine", "Pal", "Nepal", "Alp", "Pin"}) {
            apps.append(app(QString(name).toLower(), name));
        }
        m_catalog->setApplications(apps);
        SearchModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setCatalog(m_catalog.get());
        for (const char *query : {"a", "al", "alp", "alpi", "p", "pi", "pin", "pine", "ne", "1+1", "al", "zz", ""}) {
            model.setQuery(query);
            SearchModel fresh;
            fresh.setCatalog(m_catalog.get());
            fresh.setQuery(query);
            QCOMPARE(targets(model), targets(fresh));
        }
    }

    void webSearchAddressIsEscaped()
    {
        QCOMPARE(LauncherActions::webSearchUrl("a&b=c #d+e%").toEncoded(),
                 QByteArray("https://duckduckgo.com/?q=a%26b%3Dc%20%23d%2Be%25"));
    }

    void categoriesUsePlainWords()
    {
        QCOMPARE(mainCategoryOf({"Qt", "KDE", "Network", "WebBrowser"}), "internet");
        QCOMPARE(mainCategoryOf({"System", "TerminalEmulator", "Utility"}), "system");
        QCOMPARE(mainCategoryOf({"X-Unknown"}), "other");
        m_catalog->setApplications(
            {app("b", "Beta", {}, {"Game"}), app("a", "alpha", {}, {"Office"}), app("c", "Gamma")});
        const QVariantList categories = m_catalog->categories();
        QCOMPARE(categories.size(), 3);
        QCOMPARE(categories[0].toMap()["label"].toString(), "Office");

        AppListModel model;
        QAbstractItemModelTester tester(&model);
        model.setCatalog(m_catalog.get());
        QCOMPARE(model.count(), 3);
        QCOMPARE(model.appIdAt(0), "a");
        model.setCategory("games");
        QCOMPARE(model.count(), 1);
        QCOMPARE(model.appIdAt(0), "b");
        QCOMPARE(model.appIdAt(1), QString());
    }

    void mostUsedShowsOnlyUsedOnes()
    {
        m_catalog->setApplications({app("a", "Alpha"), app("b", "Beta"), app("c", "Gamma")});
        AppListModel model;
        model.setCatalog(m_catalog.get());
        model.setMostUsed(2);
        QCOMPARE(model.count(), 0);
        m_catalog->recordLaunch("c");
        m_catalog->recordLaunch("c");
        m_catalog->recordLaunch("a");
        m_catalog->recordLaunch("not-installed");
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.appIdAt(0), "c");
        QCOMPARE(model.appIdAt(1), "a");
        m_catalog->clearUsage();
        QCOMPARE(model.count(), 0);
    }

    void isInstantForAThousandApplications()
    {
        QList<AppEntry> apps;
        for (int i = 0; i < 1000; ++i) {
            apps.append(app(QString("org.example.app%1").arg(i), QString("Example Application %1").arg(i * 7919 % 1000),
                            "A generic name for a tool", {"Utility"}, {"editor", "picture", "viewer", "network"}));
        }
        m_catalog->setApplications(apps);
        SearchModel model;
        model.setCatalog(m_catalog.get());

        std::clock_t worst = 0;
        // The last ones match nothing, so every kind of comparison runs.
        for (const QString &text : {QStringLiteral("application"), QStringLiteral("viewer"),
                                    QStringLiteral("aplicatoin"), QStringLiteral("completely different words")}) {
            for (qsizetype length = 1; length <= text.size(); ++length) {
                // Processor time, because waiting for other programs on a busy
                // machine says nothing about the search.
                std::clock_t fastest = std::numeric_limits<std::clock_t>::max();
                for (int run = 0; run < 5; ++run) {
                    model.setQuery({});
                    const std::clock_t start = std::clock();
                    model.setQuery(text.left(length));
                    fastest = std::min(fastest, std::clock() - start);
                }
                worst = std::max(worst, fastest);
            }
        }
        const double milliseconds = 1000.0 * double(worst) / CLOCKS_PER_SEC;
        qInfo("Slowest key press with 1000 applications: %.2f ms", milliseconds);
        // One frame at 60 Hz. This is a debug build.
        QVERIFY(milliseconds < 16);
    }

private:
    static QStringList targets(const SearchModel &model)
    {
        QStringList result;
        for (int row = 0; row < model.count(); ++row) {
            result.append(model.get(row)["target"].toString());
        }
        return result;
    }

    static QList<int> kinds(const SearchModel &model)
    {
        QList<int> result;
        for (int row = 0; row < model.count(); ++row) {
            result.append(model.get(row)["kind"].toInt());
        }
        return result;
    }

    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<AppCatalog> m_catalog;
};

QTEST_GUILESS_MAIN(TestSearch)
#include "tst_search.moc"
