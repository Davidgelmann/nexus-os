#pragma once

#include "apptest.h"
#include "mockservices.h"

#include <QDateTime>
#include <QProcess>

using namespace Qt::StringLiterals;

inline QVariantMap update(const QString &name, const QString &version, const QString &summary, const QString &kind)
{
    return {{u"id"_s, name},         {u"name"_s, name}, {u"version"_s, version}, {u"architecture"_s, u"amd64"_s},
            {u"summary"_s, summary}, {u"kind"_s, kind}};
}

inline QVariantMap job(const QString &id, const QString &kind, double fraction, const QString &stage, bool cancellable)
{
    return {{u"id"_s, id},
            {u"kind"_s, kind},
            {u"fraction"_s, fraction},
            {u"stage"_s, stage},
            {u"cancellable"_s, cancellable}};
}

inline const QVariantList Updates{
    update(u"openssl"_s, u"3.5.0-2ubuntu3"_s, u"Secure Sockets Layer toolkit - cryptographic utility"_s, u"security"_s),
    update(u"libssl3t64"_s, u"3.5.0-2ubuntu3"_s, u"Secure Sockets Layer toolkit - shared libraries"_s, u"security"_s),
    update(u"mesa-vulkan-drivers"_s, u"26.0.4-1ubuntu1~26.04.1"_s, u"Mesa Vulkan graphics drivers"_s, u"bugfix"_s),
    update(u"nano"_s, u"8.6-1"_s, u"small, friendly text editor inspired by Pico"_s, u"normal"_s),
    update(u"gjs"_s, u"1.86.0-1"_s, u"Mozilla-based javascript bindings"_s, u"blocked"_s),
};

inline const QVariantList AppUpdateList{
    QVariantMap{{u"ref"_s, u"app/org.gimp.GIMP/x86_64/stable"_s},
                {u"id"_s, u"org.gimp.GIMP"_s},
                {u"name"_s, u"GNU Image Manipulation Program"_s},
                {u"downloadBytes"_s, QVariant::fromValue<quint64>(84'300'000)}},
    QVariantMap{{u"ref"_s, u"app/org.videolan.VLC/x86_64/stable"_s},
                {u"id"_s, u"org.videolan.VLC"_s},
                {u"name"_s, u"VLC"_s},
                {u"downloadBytes"_s, QVariant::fromValue<quint64>(31'000'000)}},
};

/// Runs the real window with mock services on a private bus.
class UpdateCenterFixture : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();
    void cleanupTestCase();

protected:
    static qint64 now() { return QDateTime::currentSecsSinceEpoch(); }

    void writeFile(const QString &name, const QByteArray &data);
    static void startServices();
    static void stopServices();
    /// Opens the window without animations.
    void load();
    void setMotion(bool enabled);
    void showPage(const QString &page);

    [[nodiscard]] QQuickItem *item(const QString &name) const;
    [[nodiscard]] QObject *object(const char *name) const { return m_window->findChild<QObject *>(name); }
    [[nodiscard]] QString text(const char *name) const;
    [[nodiscard]] double progress() const;
    [[nodiscard]] QString title() const { return text("statusTitle"); }

    /// Clicks once the button is there and has stopped moving.
    void click(const char *name);
    /// Light, dark and narrow. Without `all` only light.
    void picture(const QString &name, bool all = true);

    const apptest::TemporaryHome m_home;
    const QTemporaryDir m_files;
    std::unique_ptr<MockService> m_updates;
    std::unique_ptr<MockService> m_flatpak;
    std::unique_ptr<MockService> m_power;
    std::unique_ptr<MockService> m_recovery;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;

private:
    static QDBusConnection mockBus() { return QDBusConnection(QStringLiteral("mock")); }
    [[nodiscard]] QObject *theme() const { return m_engine->singletonInstance<QObject *>("Nexus.UI", "Theme"); }

    QProcess m_daemon;
};
