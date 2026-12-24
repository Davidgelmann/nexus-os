#include "notificationlist.h"

#include "notificationtext.h"

#include <notificationmanager/job.h>
#include <notificationmanager/notifications.h>

#include <QImage>
#include <QTextDocumentFragment>

#include <algorithm>

using NotificationManager::Job;
using NotificationManager::Notifications;

namespace
{

// Long enough for two lines. A program can send much more.
constexpr qsizetype MaximumSummary = 300;
constexpr qsizetype MaximumLabel = 80;
// More buttons would fill the screen.
constexpr qsizetype MaximumActions = 6;

QString line(const QVariant &value, qsizetype length)
{
    return value.toString().simplified().left(length);
}

QStringList labels(const QVariant &value)
{
    QStringList result = value.toStringList().mid(0, MaximumActions);
    std::ranges::for_each(result, [](QString &label) { label = line(label, MaximumLabel); });
    return result;
}

bool isJob(const QModelIndex &source)
{
    return source.data(Notifications::TypeRole).toInt() == Notifications::JobType;
}

QString body(const QModelIndex &source)
{
    return nexus::safeMarkup(source.data(Notifications::BodyRole).toString(),
                             isJob(source) ? nexus::LinkPolicy::WebAndFiles : nexus::LinkPolicy::WebOnly);
}

QUrl result(const QModelIndex &source)
{
    if (!isJob(source) || source.data(Notifications::JobStateRole).toInt() != Notifications::JobStateStopped ||
        source.data(Notifications::JobErrorRole).toInt() != 0) {
        return {};
    }
    const auto *job = source.data(Notifications::JobDetailsRole).value<Job *>();
    const QUrl url = job != nullptr ? job->effectiveDestUrl() : QUrl();
    return url.isLocalFile() ? url : QUrl();
}

} // namespace

NotificationList::NotificationList(Notifications *notifications, QObject *parent)
    : QIdentityProxyModel(parent)
    , m_notifications(notifications)
{
    setSourceModel(notifications);
    // The roles here are not the roles of the library, so tell about all of them.
    connect(notifications, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &first, const QModelIndex &last) {
                Q_EMIT dataChanged(mapFromSource(first), mapFromSource(last));
            });
    connect(this, &QAbstractItemModel::rowsInserted, this, &NotificationList::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &NotificationList::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &NotificationList::countChanged);
}

QVariant NotificationList::data(const QModelIndex &index, int role) const
{
    const QModelIndex source = mapToSource(index);
    if (!source.isValid()) {
        return {};
    }
    switch (role) {
    case GroupRole:
        return source.data(Notifications::IsGroupRole).toBool();
    case GroupedRole:
        return source.data(Notifications::IsInGroupRole).toBool();
    case GroupCountRole:
        return source.data(Notifications::GroupChildrenCountRole).toInt();
    case GroupHiddenRole:
        return std::max(0, source.data(Notifications::GroupChildrenCountRole).toInt() -
                               source.data(Notifications::ExpandedGroupChildrenCountRole).toInt());
    case GroupExpandedRole:
        return source.data(Notifications::IsGroupExpandedRole).toBool();
    case KeyRole:
        return source.data(Notifications::IdRole).toInt();
    case JobRole:
        return isJob(source);
    case SummaryRole:
        return line(source.data(Notifications::SummaryRole), MaximumSummary);
    case BodyRole:
        return body(source);
    case SpokenRole:
        return QTextDocumentFragment::fromHtml(body(source)).toPlainText();
    case AppNameRole:
        return line(source.data(Notifications::ApplicationNameRole), MaximumLabel);
    case AppIconRole:
        return nexus::safeIconName(source.data(Notifications::ApplicationIconNameRole).toString());
    case OriginRole:
        return line(source.data(Notifications::OriginNameRole), MaximumLabel);
    case IconRole:
        return nexus::safeIconName(source.data(Notifications::IconNameRole).toString());
    case ImageRole:
        return QVariant::fromValue(source.data(Notifications::ImageRole).value<QImage>());
    case TimeRole: {
        const QDateTime updated = source.data(Notifications::UpdatedRole).toDateTime();
        return updated.isValid() ? updated : source.data(Notifications::CreatedRole).toDateTime();
    }
    case CriticalRole:
        return source.data(Notifications::UrgencyRole).toInt() == Notifications::CriticalUrgency;
    case TimeoutRole:
        return source.data(Notifications::TimeoutRole).toInt();
    case DefaultActionRole:
        return source.data(Notifications::HasDefaultActionRole).toBool();
    case ActionNamesRole:
        return source.data(Notifications::ActionNamesRole).toStringList().mid(0, MaximumActions);
    case ActionLabelsRole:
        return labels(source.data(Notifications::ActionLabelsRole));
    case ReplyRole:
        return source.data(Notifications::HasReplyActionRole).toBool();
    case ReplyLabelRole:
        return line(source.data(Notifications::ReplyActionLabelRole), MaximumLabel);
    case ReplyHintRole:
        return line(source.data(Notifications::ReplyPlaceholderTextRole), MaximumLabel);
    case ReplySendRole:
        return line(source.data(Notifications::ReplySubmitButtonTextRole), MaximumLabel);
    case RunningRole:
        return isJob(source) && source.data(Notifications::JobStateRole).toInt() != Notifications::JobStateStopped;
    case PausedRole:
        return isJob(source) && source.data(Notifications::JobStateRole).toInt() == Notifications::JobStateSuspended;
    case FailedRole:
        return isJob(source) && source.data(Notifications::JobErrorRole).toInt() != 0;
    case PercentRole:
        return std::clamp(source.data(Notifications::PercentageRole).toInt(), 0, 100);
    case CanPauseRole:
        return source.data(Notifications::SuspendableRole).toBool();
    case CanCancelRole:
        return source.data(Notifications::KillableRole).toBool();
    case ResultRole:
        return result(source);
    default:
        return source.data(role);
    }
}

QHash<int, QByteArray> NotificationList::roleNames() const
{
    return {
        {GroupRole, "group"},
        {GroupedRole, "grouped"},
        {GroupCountRole, "groupCount"},
        {GroupHiddenRole, "groupHidden"},
        {GroupExpandedRole, "groupExpanded"},
        {KeyRole, "key"},
        {JobRole, "job"},
        {SummaryRole, "summary"},
        {BodyRole, "body"},
        {SpokenRole, "spoken"},
        {AppNameRole, "appName"},
        {AppIconRole, "appIcon"},
        {OriginRole, "origin"},
        {IconRole, "icon"},
        {ImageRole, "image"},
        {TimeRole, "time"},
        {CriticalRole, "critical"},
        {TimeoutRole, "timeout"},
        {DefaultActionRole, "defaultAction"},
        {ActionNamesRole, "actionNames"},
        {ActionLabelsRole, "actionLabels"},
        {ReplyRole, "canReply"},
        {ReplyLabelRole, "replyLabel"},
        {ReplyHintRole, "replyHint"},
        {ReplySendRole, "replySend"},
        {RunningRole, "running"},
        {PausedRole, "paused"},
        {FailedRole, "failed"},
        {PercentRole, "percent"},
        {CanPauseRole, "canPause"},
        {CanCancelRole, "canCancel"},
        {ResultRole, "result"},
    };
}

QModelIndex NotificationList::sourceRow(int row) const
{
    // Delegates that fade out have row -1.
    return mapToSource(index(row, 0));
}

void NotificationList::close(int row)
{
    const QModelIndex source = sourceRow(row);
    if (!source.isValid()) {
        return;
    }
    if (!source.data(Notifications::IsGroupRole).toBool() && !source.data(Notifications::ClosableRole).toBool()) {
        dismiss(row); // A running job goes on.
        return;
    }
    m_notifications->close(source);
}

void NotificationList::expire(int row)
{
    if (const QModelIndex source = sourceRow(row); source.isValid()) {
        m_notifications->expire(source);
    }
}

void NotificationList::dismiss(int row)
{
    const QModelIndex source = sourceRow(row);
    if (!source.isValid()) {
        return;
    }
    const bool critical = source.data(Notifications::UrgencyRole).toInt() == Notifications::CriticalUrgency;
    if (!isJob(source) && !critical) {
        m_notifications->startTimeout(source);
    }
    m_notifications->setData(source, true, Notifications::DismissedRole);
}

void NotificationList::closeAll()
{
    // From the end, because every call removes rows, some of them later.
    for (int row = rowCount() - 1; row >= 0; --row) {
        const QModelIndex source = sourceRow(row);
        if (source.isValid() && !source.data(Notifications::IsInGroupRole).toBool()) {
            m_notifications->close(source);
        }
    }
}

void NotificationList::invokeDefault(int row)
{
    const QModelIndex source = sourceRow(row);
    if (source.isValid() && source.data(Notifications::HasDefaultActionRole).toBool()) {
        m_notifications->invokeDefaultAction(
            source, source.data(Notifications::ResidentRole).toBool() ? Notifications::None : Notifications::Close);
    }
}

void NotificationList::invoke(int row, const QString &action)
{
    if (const QModelIndex source = sourceRow(row); source.isValid()) {
        m_notifications->invokeAction(source, action,
                                      source.data(Notifications::ResidentRole).toBool() ? Notifications::None
                                                                                        : Notifications::Close);
    }
}

void NotificationList::reply(int row, const QString &text)
{
    const QModelIndex source = sourceRow(row);
    if (source.isValid() && !text.trimmed().isEmpty()) {
        m_notifications->reply(source, text,
                               source.data(Notifications::ResidentRole).toBool() ? Notifications::None
                                                                                 : Notifications::Close);
    }
}

void NotificationList::holdTimeout(int row)
{
    const QModelIndex source = sourceRow(row);
    if (source.isValid() && !isJob(source)) {
        m_notifications->stopTimeout(source);
    }
}

void NotificationList::pauseJob(int row)
{
    if (const QModelIndex source = sourceRow(row); source.isValid()) {
        m_notifications->suspendJob(source);
    }
}

void NotificationList::resumeJob(int row)
{
    if (const QModelIndex source = sourceRow(row); source.isValid()) {
        m_notifications->resumeJob(source);
    }
}

void NotificationList::cancelJob(int row)
{
    if (const QModelIndex source = sourceRow(row); source.isValid()) {
        m_notifications->killJob(source);
    }
}

void NotificationList::setGroupExpanded(int row, bool expanded)
{
    if (const QModelIndex source = sourceRow(row); source.isValid()) {
        m_notifications->setData(source, expanded, Notifications::IsGroupExpandedRole);
    }
}
