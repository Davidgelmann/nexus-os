#pragma once

#include "searchquery.h"

#include <QList>
#include <QString>
#include <QStringList>

struct AppAction {
    QString id;
    QString label;
    QString icon;

    bool operator==(const AppAction &) const = default;
};

/// One installed application, as its desktop file describes it.
struct AppEntry {
    /// Desktop file ID without ".desktop".
    QString id;
    QString name;
    QString genericName;
    QString comment;
    QString icon;
    QStringList keywords;
    QStringList categories;
    QList<AppAction> actions;
    /// One of the main categories, see mainCategories().
    QString mainCategory;
    nexus::SearchTerms terms;

    /// Fills what follows from the other fields.
    void prepare();

    [[nodiscard]] bool sameAs(const AppEntry &other) const;
};

/// One page of the system settings.
struct SettingsModule {
    QString id;
    QString name;
    QString comment;
    QString icon;
    nexus::SearchTerms terms;
};

struct AppCategory {
    QString id;
    QString label;
};

/// In display order, with translated labels.
[[nodiscard]] QList<AppCategory> mainCategories();
/// The first freedesktop category that belongs to a main one decides.
[[nodiscard]] QString mainCategoryOf(const QStringList &categories);
