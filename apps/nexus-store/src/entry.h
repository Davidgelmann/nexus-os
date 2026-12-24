#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <algorithm>

/// Names of the sources, as used in QML.
inline constexpr QLatin1StringView FlatpakSourceId{"flatpak"};
inline constexpr QLatin1StringView UbuntuSourceId{"ubuntu"};

/// One way to get an application.
struct Offer {
    QString source;
    /// What the source calls it: a Flatpak ID or the name of a package.
    QString handle;
    /// Newest version the catalogue mentions. Often empty.
    QString version;
};

/// An application of the catalogue. All sources that have it share one entry.
struct Entry {
    /// See applicationid::key().
    QString key;
    QString name;
    QString summary;
    /// Icon theme name or absolute path. Never an address.
    QString icon;
    QString developer;
    QStringList categories;
    QStringList desktopIds;
    /// Newest release in the catalogue, or invalid.
    QDateTime released;
    QList<Offer> offers;

    [[nodiscard]] const Offer *offer(QAnyStringView source) const
    {
        const auto found = std::find_if(offers.cbegin(), offers.cend(),
                                        [source](const Offer &offer) { return offer.source == source; });
        return found == offers.cend() ? nullptr : &*found;
    }
};

/// Texts and pictures for an application's page.
struct EntryTexts {
    QString name;
    QString summary;
    QString icon;
    QString developer;
    QString license;
    QString homepage;
    QString version;
    /// See markup::blocks().
    QVariantList description;
    /// { thumbnail, picture, caption } objects with https addresses.
    QVariantList screenshots;
};
