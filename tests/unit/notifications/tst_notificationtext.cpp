#include "iconprovider.h"
#include "notificationtext.h"

#include <QLocale>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

using namespace Qt::StringLiterals;
using nexus::LinkPolicy;

/// Everything here comes from other programs, so it can be hostile.
class TestNotificationText : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedKingdom)); }

    void safeMarkup_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("markup");
        QTest::newRow("empty") << QString() << QString();
        QTest::newRow("plain") << u"Hello"_s << u"Hello"_s;
        QTest::newRow("allowed") << u"<b>a</b><i>b</i><u>c</u>"_s << u"<b>a</b><i>b</i><u>c</u>"_s;
        QTest::newRow("line break") << u"a<br/>b"_s << u"a<br>b"_s;
        QTest::newRow("document") << u"<?xml version=\"1.0\"?><html>a <b>b</b></html>"_s << u"a <b>b</b>"_s;
        QTest::newRow("remote image") << u"<img src=\"http://example.org/a.png\" alt=\"cat\"/>!"_s << u"cat!"_s;
        QTest::newRow("local image") << u"<img src=\"file:///etc/passwd\"/>x"_s << u"x"_s;
        QTest::newRow("only an image") << u"<b><img src=\"file:///a.png\"/></b> "_s << QString();
        QTest::newRow("unknown element") << u"<h1 onclick=\"x\">a</h1><table><tr>b</tr></table>"_s << u"ab"_s;
        QTest::newRow("web link") << u"<a href=\"https://example.org/?a=1&amp;b=2\">x</a>"_s
                                  << u"<a href=\"https://example.org/?a=1&amp;b=2\">x</a>"_s;
        QTest::newRow("script link") << u"<a href=\"javascript:run()\">x</a>"_s << u"x"_s;
        QTest::newRow("file link") << u"<a href=\"file:///usr/bin/true\">x</a>"_s << u"x"_s;
        QTest::newRow("escaped") << u"&lt;img src=x&gt; &amp;"_s << u"&lt;img src=x&gt; &amp;"_s;
        QTest::newRow("not markup") << u"a < b & c\nd"_s << u"a &lt; b &amp; c<br>d"_s;
        QTest::newRow("not closed") << u"<b>x"_s << u"&lt;b&gt;x"_s;
        QTest::newRow("entity") << u"<!DOCTYPE x [<!ENTITY e \"boom\">]>&e;"_s
                                << u"&lt;!DOCTYPE x [&lt;!ENTITY e &quot;boom&quot;&gt;]&gt;&amp;e;"_s;
    }

    void safeMarkup()
    {
        QFETCH(QString, text);
        QFETCH(QString, markup);
        QCOMPARE(nexus::safeMarkup(text), markup);
    }

    void limitsLengthAndDepth()
    {
        const QString result = nexus::safeMarkup(u"<b>"_s + QString(100'000, u'x') + u"</b>"_s);
        QVERIFY(result.size() < 2100);
        QVERIFY(result.endsWith(u"</b>"_s));
        const QString deep = QString(u"<b>"_s).repeated(500) + u'x' + QString(u"</b>"_s).repeated(500);
        QVERIFY(nexus::safeMarkup(deep).count(u"<b>"_s) <= 16);
    }

    void limitsMarkupWithoutText()
    {
        // Elements and addresses need memory and layout time too.
        QVERIFY(nexus::safeMarkup(u'x' + QString(u"<br/>"_s).repeated(100'000)).size() < 20'000);
        QVERIFY(nexus::safeMarkup(u'x' + QString(u"<b></b>"_s).repeated(100'000)).size() < 20'000);
        const QString link = u"<a href=\"https://example.org/"_s + QString(100'000, u'x') + u"\">x</a>"_s;
        QVERIFY(nexus::safeMarkup(link).size() < 20'000);
    }

    void linkPolicies()
    {
        QVERIFY(nexus::isSafeLink(u"mailto:a@example.org"_s));
        QVERIFY(!nexus::isSafeLink(u"file:///tmp"_s));
        QVERIFY(nexus::isSafeLink(u"file:///tmp"_s, LinkPolicy::WebAndFiles));
        QVERIFY(!nexus::isSafeLink(u"file://server/share"_s, LinkPolicy::WebAndFiles));
        QVERIFY(!nexus::isSafeLink(u"smb://server/share"_s, LinkPolicy::WebAndFiles));
        QVERIFY(!nexus::isSafeLink(u"https:"_s));
        QVERIFY(!nexus::isSafeLink(u"relative"_s));
    }

    void iconNames()
    {
        QCOMPARE(nexus::safeIconName(u"mail-unread"_s), u"mail-unread"_s);
        QCOMPARE(nexus::safeIconName(u"/dev/zero"_s), QString());
        QCOMPARE(nexus::safeIconName(u"/does/not/exist.png"_s), QString());
        QCOMPARE(nexus::safeIconName(u"http://example.org/a.png"_s), QString());
        const QTemporaryDir folder;
        const QString picture = folder.filePath(u"a.png"_s);
        QVERIFY(QImage(1, 1, QImage::Format_ARGB32).save(picture));
        QCOMPARE(nexus::safeIconName(picture), picture);
        QCOMPARE(nexus::safeIconName(QUrl::fromLocalFile(picture).toString()), picture);
    }

    void times()
    {
        const QDateTime now(QDate(2026, 12, 23), QTime(15, 0));
        QCOMPARE(nexus::timeText(now, now), u"now"_s);
        QCOMPARE(nexus::timeText(now.addSecs(30), now), u"now"_s); // The clock was changed.
        QCOMPARE(nexus::timeText(now.addSecs(-125), now), u"2 min"_s);
        QCOMPARE(nexus::timeText(now.addSecs(-7200).toUTC(), now), u"13:00"_s);
        QCOMPARE(nexus::timeText(now.addDays(-1), now), u"Tue 15:00"_s);
        QCOMPARE(nexus::timeText(now.addDays(-30), now), u"23/11/2026"_s);
        QCOMPARE(nexus::timeText({}, now), QString());
    }

    /// Dark symbols of the icon theme must stay visible in dark mode.
    void iconsOnDarkSurfaces()
    {
        const QTemporaryDir folder;
        const auto shown = [&folder](const QColor &colour) {
            const QString file = folder.filePath(colour.name().mid(1) + u".png"_s);
            QImage image(16, 16, QImage::Format_ARGB32);
            image.fill(colour);
            image.save(file);
            const QString id = QString::fromLatin1(QUrl::toPercentEncoding(file)) + u"?dark"_s;
            return IconProvider().requestPixmap(id, nullptr, QSize(16, 16)).toImage().pixelColor(8, 8);
        };
        QVERIFY(shown(QColor(0x23, 0x26, 0x29)).lightness() > 200);
        QCOMPARE(shown(QColor(0x80, 0, 0)), QColor(0x80, 0, 0));
        QCOMPARE(shown(Qt::white), QColor(Qt::white));
    }
};

QTEST_MAIN(TestNotificationText)
#include "tst_notificationtext.moc"
