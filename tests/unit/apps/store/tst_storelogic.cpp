#include "applicationid.h"
#include "essentialpackages.h"
#include "markup.h"
#include "sourcebackend.h"

#include <QLocale>
#include <QTest>

using namespace Qt::StringLiterals;

/// The parts without state: IDs, descriptions, protected packages, sentences.
class TestStoreLogic : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsRequests_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("key");
        QTest::newRow("address") << u"appstream://org.kde.kate"_s << u"org.kde.kate"_s;
        QTest::newRow("capitals stay") << u"appstream://org.gnome.Maps"_s << u"org.gnome.Maps"_s;
        QTest::newRow("old form") << u"appstream://org.kde.kate.desktop"_s << u"org.kde.kate"_s;
        QTest::newRow("slash at the end") << u"appstream://org.kde.kate/"_s << u"org.kde.kate"_s;
        QTest::newRow("no slashes") << u"appstream:org.kde.kate"_s << u"org.kde.kate"_s;
        QTest::newRow("plain ID") << u"org.kde.kate"_s << u"org.kde.kate"_s;
        QTest::newRow("empty") << u"appstream://"_s << QString();
        QTest::newRow("path") << u"appstream://../../etc/passwd"_s << QString();
        QTest::newRow("dots") << u"appstream://org..kate"_s << QString();
        QTest::newRow("option") << u"--force"_s << QString();
        QTest::newRow("space") << u"appstream://org.kde.kate rm"_s << QString();
        QTest::newRow("line end") << u"org.kde.kate\n"_s << QString();
        QTest::newRow("other scheme") << u"https://org.kde.kate"_s << QString();
        QTest::newRow("too long") << QString(300, u'a') << QString();
    }

    void readsRequests()
    {
        QFETCH(const QString, text);
        QFETCH(const QString, key);
        QCOMPARE(applicationid::fromRequest(text), key);
    }

    void splitsDescriptions()
    {
        const QVariantList blocks = markup::blocks(
            u"<p>First <em>part</em>\n  of it.</p><ul><li>One</li><li>Two</li></ul><ol><li>A</li><li>B</li></ol>"_s);
        QStringList lines;
        for (const QVariant &block : blocks) {
            lines.append(block.toMap().value(u"kind"_s).toString() + u'|' + block.toMap().value(u"text"_s).toString());
        }
        QCOMPARE(lines, QStringList({u"paragraph|First part of it."_s, u"bullet|One"_s, u"bullet|Two"_s, u"1.|A"_s,
                                     u"2.|B"_s}));
    }

    void keepsOnlyTextOfHostileMarkup()
    {
        const QVariantList blocks =
            markup::blocks(u"<p>See <a href=\"https://bad.example\">this</a><img src=\"file:///etc/passwd\"/></p>"_s);
        QCOMPARE(blocks.size(), 1);
        QCOMPARE(blocks.first().toMap().value(u"text"_s).toString(), u"See this"_s);
    }

    void survivesBrokenMarkup()
    {
        QCOMPARE(markup::blocks(u"<p>Good</p><p>Half <b"_s).first().toMap().value(u"text"_s).toString(), u"Good"_s);
        QCOMPARE(markup::blocks(u"One\n\nTwo"_s).size(), 2);
        QVERIFY(markup::blocks({}).isEmpty());
        QVERIFY(markup::blocks(u"<p>x</p>"_s.repeated(5000)).size() <= 200);
    }

    void shortensLines()
    {
        QCOMPARE(markup::line(u"  Two\nlines "_s), u"Two lines"_s);
        QCOMPARE(markup::line(u"x"_s.repeated(1000000)).size(), 200);
        QCOMPARE(markup::line(u"12345"_s, 5), u"12345"_s);
        QCOMPARE(markup::line(u"123456"_s, 5), u"1234\u2026"_s);
    }

    void protectsTheSystem_data()
    {
        QTest::addColumn<bool>("essential");
        for (const char *name : {"nexus-shell",
                                 "nexus-store",
                                 "plasma-desktop",
                                 "plasma-workspace",
                                 "kwin-wayland",
                                 "systemd",
                                 "systemd-sysv",
                                 "libc6",
                                 "linux-image-generic",
                                 "sddm",
                                 "libkf6kiocore6",
                                 "libqt6core6t64",
                                 "apt",
                                 "dbus",
                                 "packagekit",
                                 "bash",
                                 "tar",
                                 "zlib1g",
                                 "cryptsetup-initramfs",
                                 "btrfs-progs",
                                 "lvm2",
                                 "libkf6i18n6",
                                 "kwin-common:amd64"}) {
            QTest::newRow(name) << true;
        }
        for (const char *name : {"kate", "kdenlive", "plasma-discover", "nexuiz", "aptitude", "libkate1",
                                 "flatpak-builder", "kwave", "gimp", "tartube", "dash-to-dock", "libreoffice-writer"}) {
            QTest::newRow(name) << false;
        }
    }

    void protectsTheSystem()
    {
        QFETCH(const bool, essential);
        QCOMPARE(isEssentialPackage(QString::fromLatin1(QTest::currentDataTag())), essential);
    }

    void explainsErrors()
    {
        QLocale::setDefault(QLocale::C);
        Operation operation;
        operation.entry.name = u"Kate"_s;
        QVERIFY(describe({}, operation).isEmpty());
        QVERIFY(describe({.error = Outcome::Error::Cancelled, .details = {}, .packages = {}}, operation).isEmpty());
        const QString text =
            describe({.error = Outcome::Error::NotAuthorized, .details = u"polkit"_s, .packages = {}}, operation);
        QVERIFY(text.startsWith("Kate could not be installed."_L1));
        QVERIFY(!text.contains("polkit"_L1));
        const QString packages =
            describe({.error = Outcome::Error::WouldRemove, .details = {}, .packages = {u"a"_s, u"b"_s}}, operation);
        QVERIFY(packages.contains("a, b"_L1));
    }
};

QTEST_GUILESS_MAIN(TestStoreLogic)
#include "tst_storelogic.moc"
