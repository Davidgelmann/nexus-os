#pragma once

#include "aptsource.h"
#include "apptest.h"
#include "fixtures.h"
#include "launchrequest.h"
#include "mockflatpak.h"
#include "mockpackagekit.h"
#include "privatebus.h"
#include "remoteimage.h"
#include "store.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQmlNetworkAccessManagerFactory>

#include <utility>

using namespace Qt::StringLiterals;

/// Answers https://pictures.example/NAME with files of a folder. Any other
/// address fails, so no test can reach the network.
class LocalPictures : public QNetworkAccessManager
{
public:
    LocalPictures(QString folder, QStringList *requests, QObject *parent)
        : QNetworkAccessManager(parent)
        , m_folder(std::move(folder))
        , m_requests(requests)
    {
    }

protected:
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &request, QIODevice *data) override
    {
        m_requests->append(request.url().toString());
        const QString file =
            request.url().host() == "pictures.example"_L1 ? m_folder + request.url().path() : u"/missing"_s;
        return QNetworkAccessManager::createRequest(operation, QNetworkRequest(QUrl::fromLocalFile(file)), data);
    }

private:
    QString m_folder;
    QStringList *m_requests;
};

class LocalPicturesFactory : public QQmlNetworkAccessManagerFactory
{
public:
    explicit LocalPicturesFactory(QString folder)
        : m_folder(std::move(folder))
    {
    }
    QNetworkAccessManager *create(QObject *parent) override { return new LocalPictures(m_folder, &requests, parent); }

    QStringList requests;

private:
    QString m_folder;
};

inline QVariantMap known(const QString &id, const QString &name, const QString &summary, const QString &icon,
                  const QString &version)
{
    return {{u"id"_s, id},
            {u"ref"_s, "app/"_L1 + id + "/x86_64/stable"_L1},
            {u"remote"_s, u"flathub"_s},
            {u"name"_s, name},
            {u"summary"_s, summary},
            {u"icon"_s, icon},
            {u"installed"_s, false},
            {u"description"_s, u"<p>A description from the service.</p>"_s},
            {u"developer"_s, u"KDE"_s},
            {u"license"_s, u"GPL-2.0-or-later"_s},
            {u"homepage"_s, QString()},
            {u"screenshots"_s, QStringList()},
            {u"version"_s, version}};
}

/// The real window with the real sources, against pretended services on buses
/// of their own and a catalogue made for the tests.
class StoreWindowTest
{
protected:
    void prepare()
    {
        m_sessionBus = std::make_unique<PrivateBus>("DBUS_SESSION_BUS_ADDRESS");
        m_systemBus = std::make_unique<PrivateBus>("DBUS_SYSTEM_BUS_ADDRESS");
        QVERIFY(!m_sessionBus->address().isEmpty() && !m_systemBus->address().isEmpty());
        const QString pictures = m_home.path() + "/pictures"_L1;
        QVERIFY(QDir().mkpath(pictures));
        QVERIFY(fixtures::screenshot({1200, 750}, QColor(24, 30, 36), QColor(60, 140, 190))
                    .save(pictures + "/kate-1.png"_L1));
        QVERIFY(fixtures::screenshot({900, 750}, QColor(244, 246, 247), QColor(70, 160, 130))
                    .save(pictures + "/kate-2.png"_L1));
        QFile large(pictures + "/large.png"_L1);
        QVERIFY(large.open(QIODevice::WriteOnly) && large.resize(RemoteImage::MaximumBytes + 1));
        QFile text(pictures + "/text.svg"_L1);
        QVERIFY(text.open(QIODevice::WriteOnly) && text.write("<svg xmlns='http://www.w3.org/2000/svg'/>") > 0);
    }

    void close()
    {
        m_engine.reset();
        m_flatpak.reset();
        m_packageKit.reset();
        Store::setPartsFactory({});
    }

    Store &store() { return *m_engine->singletonInstance<Store *>("Nexus.Store", "Store"); }

    void startServices()
    {
        MockPackages packages;
        packages.packages = {
            {u"kate"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = false, .size = 9400000}},
            {u"gwenview"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 7000000}},
            {u"dolphin"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 8000000}},
            {u"okular"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 8000000}},
            {u"kpat"_s, {.version = u"4:25.08.1-0ubuntu1"_s, .installed = true, .size = 8000000}},
        };
        packages.removedWith.insert(u"gwenview"_s, {u"gwenview-plugins"_s, u"kamera"_s});
        packages.removedWith.insert(u"dolphin"_s, {u"nexus-files"_s, u"plasma-desktop"_s});
        m_packageKit = std::make_unique<MockPackageKit>(m_systemBus->address(), packages);

        MockFlatpakState flatpak;
        flatpak.remotes = {{{u"name"_s, u"flathub"_s},
                            {u"title"_s, u"Flathub"_s},
                            {u"url"_s, u"https://dl.flathub.org/repo/"_s},
                            {u"enabled"_s, true}}};
        flatpak.known = {
            known(u"org.kde.kate"_s, u"Kate"_s, u"Text editor for documents and code"_s, u"kate"_s, u"25.08.3"_s),
            known(u"org.kde.elisa"_s, u"Elisa"_s, u"Play your music"_s, u"org.kde.elisa"_s, u"25.08.2"_s),
        };
        flatpak.installed = {{{u"ref"_s, u"app/org.kde.krita/x86_64/stable"_s},
                              {u"id"_s, u"org.kde.krita"_s},
                              {u"name"_s, u"Krita"_s},
                              {u"version"_s, u"5.2.14"_s},
                              {u"summary"_s, u"Paint and draw illustrations"_s},
                              {u"icon"_s, u"kolourpaint"_s},
                              {u"installedBytes"_s, qulonglong(300000000)},
                              {u"remote"_s, u"flathub"_s},
                              {u"kind"_s, u"app"_s}}};
        m_flatpak = std::make_unique<MockFlatpak>(m_sessionBus->address(), flatpak);
    }

    bool open(bool withCatalogue)
    {
        QDir(m_home.path() + "/catalogue"_L1).removeRecursively();
        QDir().mkpath(m_home.path() + "/catalogue"_L1);
        const QString folder =
            withCatalogue ? fixtures::catalogueFolder(m_home.path(), true) : m_home.path() + "/catalogue"_L1;
        Store::setPartsFactory([folder] {
            Store::Parts parts;
            parts.catalogue =
                std::make_unique<Catalogue>(Catalogue::Options{.directory = folder, .flatpak = false});
            parts.sources.push_back(std::make_unique<FlatpakSource>());
            parts.sources.push_back(std::make_unique<AptSource>());
            return parts;
        });
        m_pictures = std::make_unique<LocalPicturesFactory>(m_home.path() + "/pictures"_L1);
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->setNetworkAccessManagerFactory(m_pictures.get());
        m_window = apptest::loadWindow(*m_engine, "Nexus.Store");
        return m_window != nullptr;
    }

    QQuickItem *visible(const QString &name) { return apptest::findByName(m_window, name); }
    QQuickItem *text(const QString &content) { return apptest::findByText(m_window, content); }
    void click(const QString &label) { apptest::click(text(label)); }
    void type(const QString &letters)
    {
        for (const QChar letter : letters) {
            QTest::keyClick(m_window, letter.toLatin1());
        }
    }
    /// Longer than the longest animation.
    static void settle() { QTest::qWait(650); }

    /// 1 is light, 2 is dark.
    void setMode(int mode)
    {
        auto *theme = m_engine->singletonInstance<QObject *>("Nexus.UI", "Theme");
        QVERIFY(theme != nullptr && theme->setProperty("mode", mode));
    }
    /// Light and dark, wide and narrow.
    void picture(const QString &name)
    {
        const QSize wide(1080, 720);
        for (const bool dark : {false, true}) {
            setMode(dark ? 2 : 1);
            for (const bool narrow : {false, true}) {
                m_window->resize(narrow ? QSize(480, 720) : wide);
                QTest::qWait(60);
                QVERIFY(apptest::savePicture(m_window, QStringLiteral(SCREENSHOT_DIR),
                                             "store-"_L1 + name + (narrow ? "-narrow"_L1 : ""_L1) +
                                                 (dark ? "-dark"_L1 : "-light"_L1)));
            }
        }
        setMode(1);
        m_window->resize(wide);
        QTest::qWait(60);
    }

    const apptest::TemporaryHome m_home;
    std::unique_ptr<PrivateBus> m_sessionBus;
    std::unique_ptr<PrivateBus> m_systemBus;
    std::unique_ptr<MockFlatpak> m_flatpak;
    std::unique_ptr<MockPackageKit> m_packageKit;
    std::unique_ptr<LocalPicturesFactory> m_pictures;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;
};
