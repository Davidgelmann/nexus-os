#pragma once

#include "entry.h"

#include <QFuture>
#include <QObject>
#include <QThreadPool>

#include <memory>

/// Category of the catalogue that has at least one application.
struct CategoryInfo {
    QString id;
    QString name;
    QString icon;
    int count = 0;
};

struct CatalogueData {
    QList<Entry> entries;
    QList<CategoryInfo> categories;
    /// Why reading failed. An empty catalogue is not an error.
    QString error;
};

/// The AppStream data of Ubuntu's archive and of the Flatpak remotes on this
/// computer. All reading and searching happens in one background thread.
class Catalogue : public QObject
{
    Q_OBJECT

public:
    struct Options {
        /// Reads only this folder of catalogue files instead of the system's.
        QString directory;
        /// Also reads what Flatpak has downloaded for its remotes.
        bool flatpak = true;
    };

    explicit Catalogue(QObject *parent = nullptr);
    explicit Catalogue(Options options, QObject *parent = nullptr);
    ~Catalogue() override;

    /// Reads everything again.
    [[nodiscard]] QFuture<CatalogueData> load();
    /// Keys of the matches, best first. Empty before load() is done.
    [[nodiscard]] QFuture<QStringList> search(const QString &text);
    /// Prefers the texts from `source` where both sources have the application.
    [[nodiscard]] QFuture<EntryTexts> texts(const QString &key, const QString &source);

private:
    struct State;

    Options m_options;
    QThreadPool m_thread;
    std::shared_ptr<State> m_state;
};
