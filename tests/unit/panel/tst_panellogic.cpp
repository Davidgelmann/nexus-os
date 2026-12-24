#include "calendarmonth.h"
#include "dbusmenu.h"
#include "minuteclock.h"
#include "statusnotifieritem.h"
#include "statusnotifierwatcher.h"
#include "trayicon.h"
#include "virtualdesktops.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

class PanelLogicTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void nextMinuteIsExact()
    {
        QCOMPARE(MinuteClock::nextMinute(0), 60);
        QCOMPARE(MinuteClock::nextMinute(59), 60);
        QCOMPARE(MinuteClock::nextMinute(60), 120);
        QCOMPARE(MinuteClock::nextMinute(1'782'000'001) % 60, 0);
    }

    void clockFormats_data()
    {
        QTest::addColumn<QLocale>("locale");
        QTest::addColumn<QString>("time");
        QTest::addColumn<QString>("date");

        QTest::newRow("en_US") << QLocale(u"en_US"_s) << u"h:mm\u202fAp"_s << u"ddd, MMM d"_s;
        QTest::newRow("en_GB") << QLocale(u"en_GB"_s) << u"HH:mm"_s << u"ddd, d MMM"_s;
        QTest::newRow("de_DE") << QLocale(u"de_DE"_s) << u"HH:mm"_s << u"ddd, d. MMM"_s;
        QTest::newRow("es_ES") << QLocale(u"es_ES"_s) << u"H:mm"_s << u"ddd, d 'de' MMM"_s;
        QTest::newRow("ja_JP") << QLocale(u"ja_JP"_s) << u"H:mm"_s << u"M月d日ddd"_s;
        QTest::newRow("C") << QLocale::c() << u"HH:mm"_s << u"ddd, d MMM"_s;
    }

    void clockFormats()
    {
        QFETCH(QLocale, locale);
        QTEST(MinuteClock::timeFormat(locale), "time");
        QTEST(MinuteClock::shortDateFormat(locale), "date");
    }

    void weekStartsAsInTheRegion()
    {
        const QDate day(2026, 12, 23);
        const CalendarMonth german(QLocale(u"de_DE"_s), day);
        QCOMPARE(german.firstCell(), QDate(2026, 11, 30));
        QCOMPARE(german.weekdays().constFirst(), u"Mo"_s);
        QCOMPARE(german.selectedDate(), u"23. Dezember 2026"_s);
        QCOMPARE(german.selectedWeekday(), u"Mittwoch"_s);
        const CalendarMonth american(QLocale(u"en_US"_s), day);
        QCOMPARE(american.firstCell(), QDate(2026, 11, 29));
        QCOMPARE(american.weekdays().constFirst(), u"Sun"_s);
        QCOMPARE(american.selectedDate(), u"December 23, 2026"_s);
        QCOMPARE(CalendarMonth(QLocale(u"ja_JP"_s), day).selectedDate(), u"2026年12月23日"_s);
        const CalendarMonth egyptian(QLocale(u"ar_EG"_s), day);
        QCOMPARE(egyptian.firstCell().dayOfWeek(), int(Qt::Saturday));
    }

    void calendarMovesAndReports()
    {
        CalendarMonth month(QLocale(u"en_GB"_s), QDate(2026, 12, 31));
        const QAbstractItemModelTester tester(&month);
        QSignalSpy monthChanged(&month, &CalendarMonth::monthChanged);
        QCOMPARE(month.title(), u"December 2026"_s);

        month.moveDays(1);
        QCOMPARE(month.selected(), QDate(2027, 1, 1));
        QCOMPARE(month.title(), u"January 2027"_s);
        QCOMPARE(monthChanged.takeFirst().at(0).toInt(), 1);
        QVERIFY(!month.todaySelected());

        month.moveDays(-7);
        QCOMPARE(monthChanged.takeFirst().at(0).toInt(), -1);

        // From the 31st to a shorter month.
        month.moveDays(6);
        QCOMPARE(month.selected(), QDate(2026, 12, 31));
        month.moveMonths(2);
        QCOMPARE(month.selected(), QDate(2027, 2, 28));

        month.select(0);
        QCOMPARE(month.selected(), QDate(2027, 2, 1));
        QCOMPARE(month.selectedIndex(), 0);
        QVERIFY(month.index(0).data(CalendarMonth::SelectedRole).toBool());
        month.select(-1);
        month.select(CalendarMonth::Cells);
        QCOMPARE(month.selected(), QDate(2027, 2, 1));
    }

    void desktopStepsStopOrWrap()
    {
        QCOMPARE(VirtualDesktops::target(0, 1, 3, false), 1);
        QCOMPARE(VirtualDesktops::target(2, 1, 3, false), 2);
        QCOMPARE(VirtualDesktops::target(0, -1, 3, false), 0);
        QCOMPARE(VirtualDesktops::target(2, 1, 3, true), 0);
        QCOMPARE(VirtualDesktops::target(0, -1, 3, true), 2);
        QCOMPARE(VirtualDesktops::target(-1, 1, 3, true), -1);
        QCOMPARE(VirtualDesktops::target(0, 1, 0, true), -1);
    }

    void trayAddresses_data()
    {
        QTest::addColumn<QString>("argument");
        QTest::addColumn<QString>("address");

        QTest::newRow("unique name") << u":1.42"_s << u":1.42/StatusNotifierItem"_s;
        QTest::newRow("name") << u"org.kde.StatusNotifierItem-12-1"_s
                              << u"org.kde.StatusNotifierItem-12-1/StatusNotifierItem"_s;
        QTest::newRow("path") << u"/org/ayatana/NotificationItem/app"_s << u":1.7/org/ayatana/NotificationItem/app"_s;
        QTest::newRow("empty") << QString() << QString();
        QTest::newRow("root") << u"/"_s << QString();
        QTest::newRow("bad path") << u"/a//b"_s << QString();
        QTest::newRow("bad name") << u"not a name"_s << QString();
        QTest::newRow("too long") << QString(300, u'a') + u".b"_s << QString();
    }

    void trayAddresses()
    {
        QFETCH(QString, argument);
        QTEST(StatusNotifierWatcher::itemAddress(argument, u":1.7"_s), "address");
    }

    void pixmapsAreChecked()
    {
        // One opaque red pixel in network byte order.
        const QByteArray red("\xff\xff\x00\x00", 4);
        const QIcon icon = StatusNotifierItem::iconFromPixmaps(QVariantList{QVariant(QVariantList{1, 1, red})});
        QCOMPARE(icon.pixmap(1).toImage().pixelColor(0, 0), QColor(Qt::red));

        QVERIFY(StatusNotifierItem::iconFromPixmaps({}).isNull());
        QVERIFY(StatusNotifierItem::iconFromPixmaps(QVariantList{QVariant(QVariantList{2, 2, red})}).isNull());
        QVERIFY(StatusNotifierItem::iconFromPixmaps(QVariantList{QVariant(QVariantList{-1, -1, red})}).isNull());
        QVERIFY(StatusNotifierItem::iconFromPixmaps(QVariantList{QVariant(QVariantList{2147483647, 2147483647, red})})
                    .isNull());
        QVERIFY(StatusNotifierItem::iconFromPixmaps({u"nonsense"_s, QVariantList{}}).isNull());
    }

    void iconFilesAreChecked()
    {
        const QTemporaryDir folder;
        QVERIFY(QDir(folder.path()).mkpath(u"apps/16"_s));
        QImage image(16, 16, QImage::Format_ARGB32);
        image.fill(Qt::red);
        const QString file = folder.filePath(u"apps/16/my-icon.png"_s);
        QVERIFY(image.save(file));
        QVERIFY(!StatusNotifierItem::iconFromName(file, {}).isNull());
        QVERIFY(!StatusNotifierItem::iconFromName(u"my-icon"_s, folder.path()).isNull());

        // Reading a pipe would wait for ever.
        const QString pipe = folder.filePath(u"pipe.png"_s);
        QCOMPARE(mkfifo(QFile::encodeName(pipe).constData(), 0600), 0);
        QVERIFY(StatusNotifierItem::iconFromName(pipe, {}).isNull());
        QVERIFY(StatusNotifierItem::iconFromName(u"/dev/zero"_s, {}).isNull());
    }

    void iconSearchIsLimited()
    {
        // The search must end before it reaches a file behind so many others.
        const QTemporaryDir folder;
        for (int i = 0; i < 3000; ++i) {
            QVERIFY(QFile(folder.filePath(u"file%1"_s.arg(i))).open(QIODevice::WriteOnly));
        }
        QCOMPARE(StatusNotifierItem::iconFiles(u"missing"_s, folder.path()).searched, 2000);
    }

    void tooltipsArePlainText()
    {
        QCOMPARE(StatusNotifierItem::plainText(u"<b>Mail</b><br/>2 &amp; more"_s), u"Mail\n2 & more"_s);
        QCOMPARE(StatusNotifierItem::plainText(u"3 < 4"_s), u"3 < 4"_s);
        QVERIFY(StatusNotifierItem::plainText(QString(100'000, u'x')).size() <= 400);
    }

    void onlyMonochromeIconsAreTinted()
    {
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QVERIFY(!TrayIcon::isMonochrome(image));
        image.setPixelColor(1, 1, QColor(35, 38, 41));
        QVERIFY(TrayIcon::isMonochrome(image));
        const QImage light = TrayIcon::tinted(image, Qt::white);
        QCOMPARE(light.pixelColor(1, 1), QColor(Qt::white));
        QCOMPARE(light.pixelColor(0, 0).alpha(), 0);

        image.setPixelColor(2, 2, Qt::white);
        QVERIFY(!TrayIcon::isMonochrome(image));
        image.setPixelColor(2, 2, Qt::transparent);
        image.setPixelColor(1, 1, Qt::red);
        QVERIFY(!TrayIcon::isMonochrome(image));
    }

    void menuLabels()
    {
        QCOMPARE(DBusMenu::plainLabel(u"_File"_s), u"File"_s);
        QCOMPARE(DBusMenu::plainLabel(u"snake__case"_s), u"snake_case"_s);
        QCOMPARE(DBusMenu::plainLabel(u"end_"_s), u"end"_s);
        QCOMPARE(DBusMenu::plainLabel(u"two\nlines"_s), u"two lines"_s);
        QVERIFY(DBusMenu::plainLabel(QString(5000, u'x')).size() <= 200);
    }

    void hugeMenusAreCut()
    {
        QVariantList entries;
        for (int i = 0; i < 400; ++i) {
            entries.append(QVariant(QVariantList{i, QVariantMap{{u"label"_s, u"A"_s}}, QVariantList()}));
        }
        QVariantList submenus;
        for (int i = 0; i < 400; ++i) {
            submenus.append(QVariant(QVariantList{
                1000 + i, QVariantMap{{u"label"_s, u"B"_s}, {u"children-display"_s, u"submenu"_s}}, entries}));
        }
        const QVariantList items = DBusMenu::parseChildren(QVariantList{0, QVariantMap(), submenus});
        qsizetype total = items.size();
        for (const QVariant &item : items) {
            total += item.toMap().value(u"submenu"_s).toList().size();
        }
        QVERIFY(total >= 400);
        QVERIFY2(total <= 2000, qPrintable(QString::number(total)));
    }

    void menuSeparatorsAreTidy()
    {
        const auto entry = [](int id, const QVariantMap &properties) {
            return QVariantList{id, properties, QVariantList()};
        };
        const QVariantMap line{{u"type"_s, u"separator"_s}};
        const QVariantMap text{{u"label"_s, u"A"_s}};
        const QVariantList items =
            DBusMenu::parseChildren(QVariantList{0, QVariantMap(),
                                                 QVariantList{entry(1, line), entry(2, text), entry(3, line),
                                                              entry(4, line), entry(5, text), entry(6, line)}});
        QList<int> ids;
        for (const QVariant &item : items) {
            ids.append(item.toMap().value(u"id"_s).toInt());
        }
        QCOMPARE(ids, QList<int>({2, 3, 5}));
        QVERIFY(DBusMenu::parseChildren(u"nonsense"_s).isEmpty());
    }
};

QTEST_MAIN(PanelLogicTest)
#include "tst_panellogic.moc"
