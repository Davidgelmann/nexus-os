#include "appentry.h"

#include <QCoreApplication>
#include <QHash>

using namespace Qt::StringLiterals;

void AppEntry::prepare()
{
    mainCategory = mainCategoryOf(categories);
    // The last part of the ID is often the program's untranslated name.
    terms = nexus::SearchTerms::from(name, QStringList{genericName, id.section(u'.', -1)} + keywords);
}

bool AppEntry::sameAs(const AppEntry &other) const
{
    return id == other.id && name == other.name && genericName == other.genericName && comment == other.comment &&
           icon == other.icon && keywords == other.keywords && categories == other.categories &&
           actions == other.actions;
}

QList<AppCategory> mainCategories()
{
    const auto text = [](const char *source) { return QCoreApplication::translate("AppCategory", source); };
    return {
        {.id = u"internet"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Internet"))},
        {.id = u"office"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Office"))},
        {.id = u"graphics"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Graphics"))},
        {.id = u"media"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Media"))},
        {.id = u"games"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Games"))},
        {.id = u"education"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Education"))},
        {.id = u"development"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Development"))},
        {.id = u"system"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "System"))},
        {.id = u"utilities"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Utilities"))},
        {.id = u"other"_s, .label = text(QT_TRANSLATE_NOOP("AppCategory", "Other"))},
    };
}

QString mainCategoryOf(const QStringList &categories)
{
    static const QHash<QString, QString> known{
        {u"Network"_s, u"internet"_s},  {u"Office"_s, u"office"_s},
        {u"Graphics"_s, u"graphics"_s}, {u"AudioVideo"_s, u"media"_s},
        {u"Audio"_s, u"media"_s},       {u"Video"_s, u"media"_s},
        {u"Game"_s, u"games"_s},        {u"Education"_s, u"education"_s},
        {u"Science"_s, u"education"_s}, {u"Development"_s, u"development"_s},
        {u"System"_s, u"system"_s},     {u"Settings"_s, u"system"_s},
        {u"Utility"_s, u"utilities"_s},
    };
    for (const QString &category : categories) {
        const auto main = known.constFind(category);
        if (main != known.cend()) {
            return *main;
        }
    }
    return u"other"_s;
}
