// An application for the session test that stays connected to the bus, which
// gdbus and notify-send cannot do.
//
//   busclient own NAME   owns a bus name until it is killed
//   busclient job        shows a job at 40 percent and prints what the user
//                        asks for: suspend, resume or cancel

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>

#include <cstdio>
#include <cstdlib>

using namespace Qt::StringLiterals;

class JobClient : public QObject
{
    Q_OBJECT

public:
    bool start()
    {
        QDBusInterface server(u"org.kde.JobViewServer"_s, u"/JobViewServer"_s, u"org.kde.JobViewServerV2"_s);
        constexpr int killableAndSuspendable = 3;
        const QDBusReply<QDBusObjectPath> path =
            server.call(u"requestView"_s, QString(), killableAndSuspendable,
                        QVariantMap{{u"application-display-name"_s, u"Files"_s},
                                    {u"application-icon-name"_s, u"system-file-manager"_s},
                                    {u"immediate"_s, true}});
        if (!path.isValid()) {
            std::fprintf(stderr, "%s\n", qPrintable(path.error().message()));
            return false;
        }
        m_path = path.value().path();
        QDBusConnection bus = QDBusConnection::sessionBus();
        const QString view = u"org.kde.JobViewV3"_s;
        bus.connect(server.service(), m_path, view, u"suspendRequested"_s, this, SLOT(suspend()));
        bus.connect(server.service(), m_path, view, u"resumeRequested"_s, this, SLOT(resume()));
        bus.connect(server.service(), m_path, view, u"cancelRequested"_s, this, SLOT(cancel()));
        update({{u"title"_s, u"Copying holiday pictures"_s}, {u"percent"_s, 40U}});
        return true;
    }

private Q_SLOTS:
    void suspend()
    {
        std::puts("suspend");
        update({{u"suspended"_s, true}});
    }
    void resume()
    {
        std::puts("resume");
        update({{u"suspended"_s, false}, {u"percent"_s, 70U}});
    }
    void cancel()
    {
        std::puts("cancel");
        QCoreApplication::quit();
    }

private:
    void update(const QVariantMap &properties)
    {
        QDBusInterface view(u"org.kde.JobViewServer"_s, m_path, u"org.kde.JobViewV3"_s);
        view.call(u"update"_s, properties);
    }

    QString m_path;
};

int main(int argc, char *argv[])
{
    const QCoreApplication app(argc, argv);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const QStringList arguments = QCoreApplication::arguments();
    JobClient job;
    if (arguments.size() == 3 && arguments.at(1) == "own"_L1) {
        const auto reply = QDBusConnection::sessionBus().interface()->registerService(arguments.at(2));
        if (reply.value() != QDBusConnectionInterface::ServiceRegistered) {
            return EXIT_FAILURE;
        }
    } else if (arguments.size() != 2 || arguments.at(1) != "job"_L1 || !job.start()) {
        std::fprintf(stderr, "usage: busclient own NAME | busclient job\n");
        return EXIT_FAILURE;
    }
    return QCoreApplication::exec();
}

#include "busclient.moc"
