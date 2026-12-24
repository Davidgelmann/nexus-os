#include "apptest.h"
#include "defaultapplications.h"
#include "installedapplications.h"
#include "sampleapplications.h"

#include <KConfig>
#include <KConfigGroup>

#include <QSignalSpy>

using namespace Qt::StringLiterals;

/// Choice of default applications, in files that other programs read.
class TestDefaultApplications : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void offersWhatIsInstalled()
    {
        DefaultApplications applications;
        applications.load();
        QCOMPARE(applications.roles().size(), 8);
        const QStringList browsers = options(applications, u"browser"_s);
        QVERIFY(browsers.contains(u"firefox"_s));
        QVERIFY(browsers.contains(u"falkon"_s));
        QVERIFY(!browsers.contains(u"dolphin"_s));
        QVERIFY(options(applications, u"terminal"_s).contains(u"konsole"_s));
        QVERIFY(options(applications, u"mail"_s).isEmpty());
        QCOMPARE(role(applications, u"mail"_s).value(u"current"_s).toString(), QString());
    }

    void changesTheBrowser()
    {
        DefaultApplications applications;
        applications.load();
        for (const QString &browser : {u"falkon"_s, u"firefox"_s, u"falkon"_s}) {
            applications.setDefault(u"browser"_s, browser);
            QCOMPARE(role(applications, u"browser"_s).value(u"current"_s).toString(), browser);
        }
        const KConfig file(u"mimeapps.list"_s, KConfig::NoGlobals);
        const KConfigGroup defaults = file.group(u"Default Applications"_s);
        QCOMPARE(defaults.readXdgListEntry("x-scheme-handler/http").value(0), u"falkon.desktop"_s);
        QCOMPARE(defaults.readXdgListEntry("x-scheme-handler/https").value(0), u"falkon.desktop"_s);
        // Falkon does not say that it can open this, so Firefox keeps it.
        QCOMPARE(defaults.readXdgListEntry("text/html").value(0), u"firefox.desktop"_s);
    }

    void keepsOtherAssociations()
    {
        const QString path =
            QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/mimeapps.list"_s;
        QFile::remove(path);
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[Default Applications]\napplication/pdf=okular.desktop;\nimage/png=gimp.desktop;\n\n"
                       "[Added Associations]\nx-scheme-handler/http=other.desktop;firefox.desktop;\n\n"
                       "[Removed Associations]\ntext/plain=kate.desktop;\n");
        }
        DefaultApplications applications;
        applications.load();
        applications.setDefault(u"browser"_s, u"firefox"_s);
        const KConfig file(u"mimeapps.list"_s, KConfig::NoGlobals);
        const auto entry = [&](const QString &group, const char *type) {
            return file.group(group).readXdgListEntry(type);
        };
        QCOMPARE(entry(u"Default Applications"_s, "application/pdf"), QStringList{u"okular.desktop"_s});
        QCOMPARE(entry(u"Default Applications"_s, "image/png"), QStringList{u"gimp.desktop"_s});
        QCOMPARE(entry(u"Default Applications"_s, "x-scheme-handler/http"), QStringList{u"firefox.desktop"_s});
        QCOMPARE(entry(u"Added Associations"_s, "x-scheme-handler/http"),
                 (QStringList{u"firefox.desktop"_s, u"other.desktop"_s}));
        QCOMPARE(entry(u"Removed Associations"_s, "text/plain"), QStringList{u"kate.desktop"_s});
    }

    void changesTheTerminal()
    {
        DefaultApplications applications;
        applications.load();
        QCOMPARE(role(applications, u"terminal"_s).value(u"current"_s).toString(), QString());
        applications.setDefault(u"terminal"_s, u"konsole"_s);
        QCOMPARE(role(applications, u"terminal"_s).value(u"current"_s).toString(), u"konsole"_s);
        const KConfig file(u"kdeglobals"_s, KConfig::NoGlobals);
        QCOMPARE(file.group(u"General"_s).readEntry("TerminalService", QString()), u"konsole.desktop"_s);
    }

    void ignoresUnknownNames()
    {
        DefaultApplications applications;
        const QSignalSpy changed(&applications, &DefaultApplications::rolesChanged);
        applications.setDefault(u"browser"_s, u"missing"_s);
        applications.setDefault(u"missing"_s, u"firefox"_s);
        QCOMPARE(changed.count(), 0);
    }

    void describesDockEntries()
    {
        const QVariantList found = InstalledApplications::describe({u"dolphin"_s, u"missing"_s});
        QCOMPARE(found.at(0).toMap().value(u"name"_s).toString(), u"Files"_s);
        QVERIFY(found.at(0).toMap().value(u"installed"_s).toBool());
        QCOMPARE(found.at(1).toMap().value(u"name"_s).toString(), u"missing"_s);
        QVERIFY(!found.at(1).toMap().value(u"installed"_s).toBool());

        const auto has = [](const QVariantList &list, const QString &id) {
            return std::ranges::any_of(list,
                                       [&](const QVariant &entry) { return entry.toMap().value(u"value"_s) == id; });
        };
        QVERIFY(has(InstalledApplications::list({}), u"dolphin"_s));
        QVERIFY(!has(InstalledApplications::list({u"dolphin"_s}), u"dolphin"_s));
    }

private:
    static QVariantMap role(const DefaultApplications &applications, const QString &id)
    {
        const QVariantList roles = applications.roles();
        for (const QVariant &role : roles) {
            if (role.toMap().value(u"id"_s) == id) {
                return role.toMap();
            }
        }
        return {};
    }

    static QStringList options(const DefaultApplications &applications, const QString &id)
    {
        QStringList result;
        const QVariantList options = role(applications, id).value(u"options"_s).toList();
        for (const QVariant &option : options) {
            result.append(option.toMap().value(u"value"_s).toString());
        }
        return result;
    }
};

int main(int argc, char *argv[])
{
    const QGuiApplication app(argc, argv);
    const apptest::TemporaryHome home;
    installSampleApplications();
    TestDefaultApplications test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_defaultapplications.moc"
