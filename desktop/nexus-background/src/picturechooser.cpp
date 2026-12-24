#include "picturechooser.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QImageReader>
#include <QLoggingCategory>
#include <QRandomGenerator>

#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcChooser, "nexus.background.chooser")

namespace
{

/// The portal's filter type (sa(us)): a name and rules. Rule type 1 is a MIME
/// type.
struct FilterRule {
    uint type = 1;
    QString pattern;
};

struct Filter {
    QString name;
    QList<FilterRule> rules;
};

QDBusArgument &operator<<(QDBusArgument &argument, const FilterRule &rule)
{
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}

// Qt fixes the form of this operator.
// NOLINTBEGIN(bugprone-return-const-ref-from-parameter)
const QDBusArgument &operator>>(const QDBusArgument &argument, FilterRule &rule)
{
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const Filter &filter)
{
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, Filter &filter)
{
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}
// NOLINTEND(bugprone-return-const-ref-from-parameter)

QString portalService()
{
    return u"org.freedesktop.portal.Desktop"_s;
}

QString requestInterface()
{
    return u"org.freedesktop.portal.Request"_s;
}

Filter pictureFilter()
{
    Filter filter{.name = PictureChooser::tr("Pictures"), .rules = {}};
    const QByteArrayList types = QImageReader::supportedMimeTypes();
    for (const QByteArray &type : types) {
        if (type.startsWith("image/")) {
            filter.rules.append({.type = 1, .pattern = QString::fromLatin1(type)});
        }
    }
    return filter;
}

} // namespace

Q_DECLARE_METATYPE(FilterRule)
Q_DECLARE_METATYPE(Filter)

PictureChooser::PictureChooser(QObject *parent)
    : QObject(parent)
    , m_portal(portalService(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    qDBusRegisterMetaType<FilterRule>();
    qDBusRegisterMetaType<QList<FilterRule>>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<QList<Filter>>();
    connect(&m_portal, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (active()) {
            fail(u"the portal ended"_s);
        }
    });
}

void PictureChooser::open(const QString &title)
{
    if (active()) {
        return;
    }
    // The portal builds the request path from the caller and this token. The
    // answer may come before the call returns, so listen first.
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString token = u"nexus%1"_s.arg(QRandomGenerator::global()->generate());
    const QString sender = bus.baseService().mid(1).replace(u'.', u'_');
    setRequest("/org/freedesktop/portal/desktop/request/%1/%2"_L1.arg(sender, token));

    QDBusMessage message = QDBusMessage::createMethodCall(portalService(), u"/org/freedesktop/portal/desktop"_s,
                                                          u"org.freedesktop.portal.FileChooser"_s, u"OpenFile"_s);
    const QVariantMap options{{u"handle_token"_s, token},
                              {u"filters"_s, QVariant::fromValue(QList<Filter>{pictureFilter()})}};
    message.setArguments({QString(), title, options});
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, asked = m_request](QDBusPendingCallWatcher *call) {
                call->deleteLater();
                const QDBusPendingReply<QDBusObjectPath> reply = *call;
                if (m_request != asked) {
                    return; // Already answered.
                }
                if (reply.isError()) {
                    fail(reply.error().message());
                } else if (reply.value().path() != m_request) {
                    setRequest(reply.value().path());
                }
            });
}

void PictureChooser::handleResponse(uint response, const QVariantMap &results)
{
    constexpr uint accepted = 0;
    constexpr uint cancelled = 1;
    if (!active()) {
        return;
    }
    if (response != accepted && response != cancelled) {
        fail(u"the portal reported an error"_s);
        return;
    }
    setRequest({});
    const QStringList uris = results.value(u"uris"_s).toStringList();
    if (response == accepted && !uris.isEmpty()) {
        Q_EMIT chosen(QUrl(uris.constFirst()));
    }
}

void PictureChooser::setRequest(const QString &path)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    const auto slot = SLOT(handleResponse(uint, QVariantMap));
    const bool wasActive = active();
    if (wasActive) {
        bus.disconnect(portalService(), m_request, requestInterface(), u"Response"_s, this, slot);
    }
    m_request = path;
    if (active()) {
        bus.connect(portalService(), m_request, requestInterface(), u"Response"_s, this, slot);
    }
    if (wasActive != active()) {
        Q_EMIT activeChanged();
    }
}

void PictureChooser::fail(const QString &reason)
{
    qCWarning(lcChooser) << "No file dialog:" << reason;
    setRequest({});
    Q_EMIT failed(tr("The file dialog could not be opened."));
}
