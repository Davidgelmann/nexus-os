#include "appupdates.h"

#include <algorithm>

using namespace Qt::StringLiterals;

QString AppUpdates::normalKind(const QString &kind) const
{
    const QString name = kind.toLower();
    if (name.contains("refresh"_L1) || name.contains("check"_L1)) {
        return u"refresh"_s;
    }
    return name.contains("update"_L1) ? u"update"_s : u"other"_s;
}

AppUpdates::Phase AppUpdates::phase() const
{
    if (!ready()) {
        return connecting() ? Connecting : Unavailable;
    }
    const QString kind = jobs().expecting() ? jobs().expectedKind() : jobKind();
    if (!kind.isEmpty()) {
        return kind == "refresh"_L1 ? Refreshing : kind == "update"_L1 ? Updating : Working;
    }
    if (!available()) {
        return Unavailable;
    }
    if (!failedAction().isEmpty()) {
        return Failed;
    }
    return m_updates.isEmpty() ? UpToDate : Available;
}

void AppUpdates::valuesUpdated()
{
    const QVariantList source = values().value(u"Updates"_s).toList();
    if (source == m_source) {
        return;
    }
    m_source = source;
    m_updates.clear();
    m_totalBytes = 0;
    for (const QVariant &value : source) {
        const QVariantMap update = value.toMap();
        const QString ref = update.value(u"ref"_s).toString();
        if (ref.isEmpty()) {
            continue;
        }
        const QString id = update.value(u"id"_s).toString();
        const QString name = update.value(u"name"_s).toString();
        const double bytes = update.value(u"downloadBytes"_s).toDouble();
        m_totalBytes += bytes;
        m_updates.append(QVariantMap{{u"ref"_s, ref},
                                     {u"id"_s, id},
                                     {u"name"_s, !name.isEmpty() ? name
                                                 : !id.isEmpty() ? id
                                                                 : ref},
                                     {u"bytes"_s, bytes}});
    }
    Q_EMIT updatesChanged();
}

void AppUpdates::refresh()
{
    if (!busy() && available()) {
        startJob(u"refresh"_s, u"Refresh"_s);
    }
}

void AppUpdates::update(const QStringList &refs)
{
    if (!busy() && available()) {
        m_wanted = refs;
        startJob(u"update"_s, u"Update"_s, {refs});
    }
}

void AppUpdates::retry()
{
    if (failedAction() == "refresh"_L1) {
        refresh();
        return;
    }
    // Some of them may have been updated before the failure.
    QStringList left;
    for (const QVariant &update : std::as_const(m_updates)) {
        const QString ref = update.toMap().value(u"ref"_s).toString();
        if (m_wanted.contains(ref)) {
            left.append(ref);
        }
    }
    if (left.isEmpty() && !m_wanted.isEmpty()) {
        refresh();
    } else {
        update(left);
    }
}
