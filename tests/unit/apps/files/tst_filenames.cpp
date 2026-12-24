#include "apptest.h"
#include "filestest.h"

using namespace Qt::StringLiterals;
using namespace filestest;

/// Checks of names and addresses. Nothing here changes a file outside its own
/// temporary folder.
class TestFileNames : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void showsOddNamesOnOneLine()
    {
        QCOMPARE(filenames::forDisplay(u"a\nb"_s), u"a\u23CEb"_s);
        QCOMPARE(filenames::forDisplay(u"photo\u202Egpj.exe"_s), u"photo\uFFFDgpj.exe"_s);
        QCOMPARE(filenames::forDisplay(u"Größe 日本.txt"_s), u"Größe 日本.txt"_s);
    }

    void addressesKeepEveryCharacter()
    {
        for (const QString &name : {u"100%25"_s, u"a?b#c"_s, u"two\nlines"_s, u" x "_s, u"file:x"_s}) {
            const QUrl child = filenames::childUrl(url(u"/some/folder"_s), name);
            QCOMPARE(child.fileName(), name);
            QCOMPARE(child.toLocalFile(), u"/some/folder/"_s + name);
            QCOMPARE(filenames::parentUrl(child), url(u"/some/folder"_s));
        }
        QCOMPARE(filenames::childUrl(url(u"/"_s), u"a"_s).toLocalFile(), u"/a"_s);
        QCOMPARE(filenames::cleaned(QUrl(u"file:///a/link/"_s)).toLocalFile(), u"/a/link"_s);
    }

    void onlyWholeItemsAreChanged()
    {
        const QUrl item = url(u"/some/item"_s);
        QCOMPARE(filenames::itemsToChange({item, item}), QList<QUrl>{item});
        for (const QUrl &bad : {QUrl(u"file:///"_s), QUrl(u"file:////"_s), QUrl(u"file:///."_s), QUrl(u"file:///a/.."_s),
                                QUrl(u"trash:/"_s), QUrl(u"https://example.org/x"_s), QUrl(u"file://server/x"_s),
                                QUrl(u"relative"_s), QUrl()}) {
            QVERIFY2(filenames::itemsToChange({item, bad}).isEmpty(), qPrintable(bad.toString()));
        }
    }

    void explainsBadNames()
    {
        write(m_folder.filePath(u"there"_s), "x");
        const QUrl folder = url(m_folder.path());
        for (const QString &name : {u""_s, u"  "_s, u"."_s, u".."_s, u"a/b"_s, QString(200, u'ß'), u"there"_s}) {
            QVERIFY2(!filenames::problemWithName(folder, name, {}).isEmpty(), qPrintable(name));
        }
        for (const QString &name : {u"-rf"_s, u"100%"_s, u"...x"_s, u"new"_s}) {
            QCOMPARE(filenames::problemWithName(folder, name, {}), QString());
        }
        QCOMPARE(filenames::problemWithName(folder, u"there"_s, u"there"_s), QString());
    }

    void suggestsFreeNames()
    {
        write(m_folder.filePath(u"a.tar.gz"_s), "x");
        write(m_folder.filePath(u"a (1).tar.gz"_s), "x");
        QCOMPARE(filenames::freeName(url(m_folder.path()), u"a.tar.gz"_s), u"a (2).tar.gz"_s);
    }

private:
    const QTemporaryDir m_folder;
};

QTEST_GUILESS_MAIN(TestFileNames)
#include "tst_filenames.moc"
