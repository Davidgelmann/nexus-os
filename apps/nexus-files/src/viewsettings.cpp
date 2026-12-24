#include "viewsettings.h"

#include <QMetaEnum>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto GridKey = "view/grid"_L1;
constexpr auto HiddenKey = "view/showHidden"_L1;
constexpr auto SortKeyKey = "view/sortKey"_L1;
constexpr auto DescendingKey = "view/descending"_L1;

} // namespace

ViewSettings::ViewSettings(QObject *parent)
    : QObject(parent)
    , m_settings(u"nexus-os"_s, u"NexusFiles"_s)
{
}

void ViewSettings::set(const QString &key, const QVariant &value)
{
    if (m_settings.value(key) != value) {
        m_settings.setValue(key, value);
        Q_EMIT changed();
    }
}

bool ViewSettings::grid() const
{
    return m_settings.value(GridKey, true).toBool();
}

void ViewSettings::setGrid(bool grid)
{
    set(GridKey, grid);
}

bool ViewSettings::showHidden() const
{
    return m_settings.value(HiddenKey, false).toBool();
}

void ViewSettings::setShowHidden(bool show)
{
    set(HiddenKey, show);
}

FolderModel::SortKey ViewSettings::sortKey() const
{
    bool known = false;
    const QByteArray name = m_settings.value(SortKeyKey).toByteArray();
    const int value = QMetaEnum::fromType<FolderModel::SortKey>().keyToValue(name.constData(), &known);
    return known ? static_cast<FolderModel::SortKey>(value) : FolderModel::SortKey::Name;
}

void ViewSettings::setSortKey(FolderModel::SortKey key)
{
    set(SortKeyKey, QString::fromLatin1(QMetaEnum::fromType<FolderModel::SortKey>().valueToKey(static_cast<int>(key))));
}

bool ViewSettings::descending() const
{
    return m_settings.value(DescendingKey, false).toBool();
}

void ViewSettings::setDescending(bool descending)
{
    set(DescendingKey, descending);
}
