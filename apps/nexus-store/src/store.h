#pragma once

#include "applicationmodel.h"
#include "catalogue.h"
#include "flatpaksource.h"
#include "jobqueue.h"
#include "sourcebackend.h"

#include <QObject>
#include <QQmlEngine>
#include <QTimer>

#include <functional>
#include <memory>
#include <vector>

/// The applications of all sources, merged by their AppStream ID, and what can
/// be done with them.
class Store : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// The catalogue is being read.
    Q_PROPERTY(bool loading READ loading NOTIFY catalogueChanged)
    /// Applications that a source offers. 0 on a fresh system.
    Q_PROPERTY(int catalogueCount READ catalogueCount NOTIFY catalogueChanged)
    Q_PROPERTY(int ubuntuCount READ ubuntuCount NOTIFY catalogueChanged)
    Q_PROPERTY(int flatpakCount READ flatpakCount NOTIFY catalogueChanged)
    Q_PROPERTY(QString catalogueError READ catalogueError NOTIFY catalogueChanged)
    /// { id, name, icon, count } objects.
    Q_PROPERTY(QVariantList categories READ categories NOTIFY catalogueChanged)
    Q_PROPERTY(ApplicationModel *recent READ recent CONSTANT)
    Q_PROPERTY(ApplicationModel *categoryResults READ categoryResults CONSTANT)
    Q_PROPERTY(ApplicationModel *searchResults READ searchResults CONSTANT)
    Q_PROPERTY(ApplicationModel *installed READ installed CONSTANT)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchChanged)
    Q_PROPERTY(JobQueue *jobs READ jobs CONSTANT)
    /// Null in tests that replace the sources.
    Q_PROPERTY(FlatpakSource *flatpak READ flatpak CONSTANT)
    Q_PROPERTY(bool flatpakReady READ flatpakReady NOTIFY sourcesChanged)
    Q_PROPERTY(bool ubuntuReady READ ubuntuReady NOTIFY sourcesChanged)
    /// Neither source has answered yet.
    Q_PROPERTY(bool checkingSources READ checkingSources NOTIFY sourcesChanged)
    /// A catalogue is being refreshed.
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY refreshingChanged)

public:
    struct Parts {
        std::unique_ptr<Catalogue> catalogue;
        std::vector<std::unique_ptr<SourceBackend>> sources;
    };

    explicit Store(QObject *parent = nullptr);
    explicit Store(Parts parts, QObject *parent = nullptr);
    ~Store() override;

    /// Replaces what the next Store is made of. For tests.
    static void setPartsFactory(const std::function<Parts()> &factory);

    [[nodiscard]] bool loading() const { return m_loading; }
    [[nodiscard]] int catalogueCount() const { return m_catalogueCount; }
    [[nodiscard]] int ubuntuCount() const { return m_ubuntuCount; }
    [[nodiscard]] int flatpakCount() const { return m_flatpakCount; }
    [[nodiscard]] QString catalogueError() const { return m_data.error; }
    [[nodiscard]] QVariantList categories() const;
    [[nodiscard]] ApplicationModel *recent() const { return m_recent; }
    [[nodiscard]] ApplicationModel *categoryResults() const { return m_categoryResults; }
    [[nodiscard]] ApplicationModel *searchResults() const { return m_searchResults; }
    [[nodiscard]] ApplicationModel *installed() const { return m_installedModel; }
    [[nodiscard]] QString searchText() const { return m_searchText; }
    void setSearchText(const QString &text);
    [[nodiscard]] bool searching() const { return m_searching; }
    [[nodiscard]] JobQueue *jobs() const { return m_jobs; }
    [[nodiscard]] FlatpakSource *flatpak() const;
    [[nodiscard]] bool flatpakReady() const;
    [[nodiscard]] bool ubuntuReady() const;
    [[nodiscard]] bool checkingSources() const;
    [[nodiscard]] bool refreshing() const;

    /// Null for an application that nobody offers and that is not installed.
    [[nodiscard]] const Entry *entry(const QString &key) const;
    [[nodiscard]] SourceBackend *source(QAnyStringView id) const;
    [[nodiscard]] Catalogue *catalogue() const { return m_parts.catalogue.get(); }
    /// IDs of the sources that this application is installed from.
    [[nodiscard]] QStringList installedSources(const QString &key) const;
    [[nodiscard]] QString sourceText(const Entry &entry) const;

    Q_INVOKABLE void showCategory(const QString &id);
    Q_INVOKABLE void install(const QString &key, const QString &source);
    /// `confirmed`: other packages that the person agreed to remove.
    Q_INVOKABLE void remove(const QString &key, const QString &source, const QStringList &confirmed, bool deleteData);
    /// Refreshes one source, or every source that is ready if `source` is empty.
    Q_INVOKABLE void refresh(const QString &source = {});
    Q_INVOKABLE void enableFlathub();
    /// Handles "appstream://ID" or an ID from the command line.
    Q_INVOKABLE void openRequest(const QString &text);

Q_SIGNALS:
    void catalogueChanged();
    /// The texts or offers of applications may be different.
    void entriesChanged();
    void searchChanged();
    void sourcesChanged();
    void installedChanged();
    void refreshingChanged();
    void openApplication(const QString &key);
    /// `text` is a sentence for the person.
    void requestFailed(const QString &text);

private:
    void readCatalogue();
    void rebuild();
    void runSearch();
    void showResults(const QString &text, const QStringList &keys);
    void addFound(const QList<Entry> &entries);
    void answerRequest();
    void onJobFinished(const Operation &operation, const Outcome &outcome);

    Parts m_parts;
    CatalogueData m_data;
    bool m_loading = false;
    bool m_loadedOnce = false;
    /// The files changed while they were being read.
    bool m_readAgain = false;
    int m_catalogueCount = 0;
    int m_ubuntuCount = 0;
    int m_flatpakCount = 0;
    QHash<QString, Entry> m_entries;
    /// Found through a source's own search and in no catalogue on disk.
    QHash<QString, Entry> m_found;
    JobQueue *m_jobs;
    ApplicationModel *m_recent;
    ApplicationModel *m_categoryResults;
    ApplicationModel *m_searchResults;
    ApplicationModel *m_installedModel;
    QString m_category;
    QString m_searchText;
    bool m_searching = false;
    QTimer m_searchDelay;
    QString m_request;
};
