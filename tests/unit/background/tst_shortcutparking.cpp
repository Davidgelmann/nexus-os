#include "shortcutparking.h"

#include <KConfig>
#include <KConfigGroup>

#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestShortcutParking : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_work = std::make_unique<QTemporaryDir>();
        QVERIFY(m_work->isValid());
    }

    void movesShortcutsThereAndBack()
    {
        write("[kwin]\nWindow Close=Alt+F4,Alt+F4,Close Window\n\n"
              "[plasmashell]\n_k_friendly_name=plasmashell\n"
              "activate application launcher=Meta\\tAlt+F1,Meta\\tAlt+F1,Activate Application Launcher\n");
        const QStringList original = keys("plasmashell");
        QCOMPARE(original.size(), 2);

        QVERIFY(parking().enterNexus());
        QCOMPARE(groups(), QStringList{"kwin"});
        QVERIFY(parking().enterNexus());
        QCOMPARE(groups(), QStringList{"kwin"});

        // The launcher takes the free key in the first session.
        append("\n[nexus-launcher]\ntoggle=Meta,Meta,Open the launcher\n");
        QVERIFY(parking().leaveNexus());
        QCOMPARE(groups(), QStringList({"kwin", "plasmashell"}));
        QCOMPARE(keys("plasmashell"), original);
        QCOMPARE(keys("kwin"), QStringList{"Window Close=Alt+F4,Alt+F4,Close Window"});
        QVERIFY(parking().leaveNexus());
        QCOMPARE(groups(), QStringList({"kwin", "plasmashell"}));

        QVERIFY(parking().enterNexus());
        QCOMPARE(groups(), QStringList({"kwin", "nexus-launcher"}));
        QCOMPARE(keys("nexus-launcher"), QStringList{"toggle=Meta,Meta,Open the launcher"});
    }

    void startsWithoutFile()
    {
        QVERIFY(parking().enterNexus());
        QVERIFY(parking().leaveNexus());
        QVERIFY(groups().isEmpty());
    }

    // NEXUS ended without leaveNexus(), then Plasma ran.
    void prefersShortcutsInUse()
    {
        write("[plasmashell]\nold=F1,F1,Old\n");
        QVERIFY(parking().enterNexus());
        append("[plasmashell]\nnew=F2,F2,New\n");
        QVERIFY(parking().enterNexus());
        QVERIFY(parking().leaveNexus());
        QCOMPARE(keys("plasmashell"), QStringList{"new=F2,F2,New"});
    }

private:
    [[nodiscard]] QString file() const { return m_work->filePath("kglobalshortcutsrc"); }
    [[nodiscard]] ShortcutParking parking() const { return {file(), m_work->filePath("state/nexus-os/parked.conf")}; }

    void append(const QByteArray &contents, QIODevice::OpenMode mode = QIODevice::Append) const
    {
        QFile shortcuts(file());
        QVERIFY(shortcuts.open(mode));
        QCOMPARE(shortcuts.write(contents), contents.size());
    }

    void write(const QByteArray &contents) const { append(contents, QIODevice::WriteOnly); }

    [[nodiscard]] QStringList groups() const
    {
        QStringList names = KConfig(file(), KConfig::SimpleConfig).groupList();
        names.sort();
        return names;
    }

    [[nodiscard]] QStringList keys(const char *group) const
    {
        const KConfig config(file(), KConfig::SimpleConfig);
        const auto entries = config.entryMap(QString::fromLatin1(group));
        QStringList result;
        for (const auto &[key, value] : entries.asKeyValueRange()) {
            result.append(key + u'=' + value);
        }
        return result;
    }

    std::unique_ptr<QTemporaryDir> m_work;
};

QTEST_GUILESS_MAIN(TestShortcutParking)
#include "tst_shortcutparking.moc"
