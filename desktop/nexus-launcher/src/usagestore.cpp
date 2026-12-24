#include "usagestore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcUsage, "nexus.launcher.usage")

namespace
{
constexpr qsizetype MaximumItems = 200;
constexpr qint64 MaximumFileSize = 256LL * 1024;
constexpr double HalfLifeInSeconds = 14.0 * 24 * 60 * 60;
constexpr double MaximumScore = 1e6;
} // namespace

UsageStore::UsageStore(const QString &path)
    : m_path(path)
{
    read();
}

QString UsageStore::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/nexus-os/launcher-usage.json"_L1;
}

double UsageStore::decayed(const Item &item, const QDateTime &now)
{
    // A clock that was set back must not raise the score.
    const double age = std::max(0.0, double(item.last.secsTo(now)));
    return item.score * std::exp2(-age / HalfLifeInSeconds);
}

double UsageStore::score(const QString &app, const QDateTime &now) const
{
    const auto item = m_items.constFind(app);
    return item == m_items.cend() ? 0 : decayed(*item, now);
}

void UsageStore::record(const QString &app, const QDateTime &now)
{
    if (app.isEmpty()) {
        return;
    }
    m_items[app] = {.score = std::min(MaximumScore, score(app, now) + 1), .last = now};
    while (m_items.size() > MaximumItems) {
        auto least = m_items.begin();
        for (auto item = m_items.begin(); item != m_items.end(); ++item) {
            if (item.key() != app && (least.key() == app || decayed(*item, now) < decayed(*least, now))) {
                least = item;
            }
        }
        m_items.erase(least);
    }
    write();
}

void UsageStore::clear()
{
    m_items.clear();
    if (QFile::exists(m_path) && !QFile::remove(m_path)) {
        qCWarning(lcUsage) << "Cannot remove" << m_path;
    }
}

void UsageStore::read()
{
    QFile file(m_path);
    if (!file.exists()) {
        return;
    }
    if (file.size() > MaximumFileSize || !file.open(QIODevice::ReadOnly)) {
        qCWarning(lcUsage) << "Cannot read" << m_path;
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        qCWarning(lcUsage) << "Ignoring" << m_path << "because it is not valid";
        return;
    }
    const QJsonObject apps = document.object();
    for (auto app = apps.begin(); app != apps.end() && m_items.size() < MaximumItems; ++app) {
        const QJsonObject values = app.value().toObject();
        const double score = values["score"_L1].toDouble();
        const QDateTime last = QDateTime::fromString(values["last"_L1].toString(), Qt::ISODate);
        if (!app.key().isEmpty() && score > 0 && score <= MaximumScore && last.isValid()) {
            m_items.insert(app.key(), {.score = score, .last = last});
        }
    }
}

void UsageStore::write() const
{
    QJsonObject apps;
    for (auto item = m_items.cbegin(); item != m_items.cend(); ++item) {
        apps.insert(item.key(), QJsonObject{{u"score"_s, item->score}, {u"last"_s, item->last.toString(Qt::ISODate)}});
    }
    QSaveFile file(m_path);
    // The permissions are set before anything is written.
    if (!QDir().mkpath(QFileInfo(m_path).path()) || !file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        file.write(QJsonDocument(apps).toJson(QJsonDocument::Compact)) < 0 || !file.commit()) {
        qCWarning(lcUsage) << "Cannot save" << m_path << file.errorString();
    }
}
