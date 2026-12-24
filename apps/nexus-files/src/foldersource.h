#pragma once

#include <KCoreDirLister>
#include <KFileItem>

#include <QAbstractListModel>
#include <QCollator>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QUrl>

#include <vector>

/// The content of one folder in the order in which it arrives, kept up to date
/// by KIO. FolderModel sorts and filters it.
class FolderSource : public QAbstractListModel
{
    Q_OBJECT

public:
    struct Entry {
        KFileItem item;
        /// Name for display, without control characters.
        QString name;
        QCollatorSortKey sortKey;
        QString typeText;
        QString iconName;
        bool typeKnown = false;
        bool selected = false;
    };

    explicit FolderSource(QObject *parent = nullptr);
    ~FolderSource() override;
    Q_DISABLE_COPY_MOVE(FolderSource)

    [[nodiscard]] QUrl url() const { return m_url; }
    void open(const QUrl &url);
    void refresh();
    void setShowHidden(bool show);

    [[nodiscard]] bool loading() const { return m_loading; }
    /// Why the folder cannot be shown, or empty.
    [[nodiscard]] QString error() const { return m_error; }

    [[nodiscard]] Entry &entry(int row) { return m_entries[static_cast<std::size_t>(row)]; }
    [[nodiscard]] const Entry &entry(int row) const { return m_entries[static_cast<std::size_t>(row)]; }

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    /// Not used. FolderModel reads the entries directly.
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;

Q_SIGNALS:
    void loadingChanged();
    void errorChanged();
    /// The folder got a new name while it was shown.
    void renamed(const QUrl &url);

private:
    [[nodiscard]] Entry makeEntry(const KFileItem &item) const;
    void add(const KFileItemList &items);
    void remove(const KFileItemList &items);
    void change(const QList<QPair<KFileItem, KFileItem>> &items);
    void setLoading(bool loading);
    void setError(const QString &error);
    void clear();
    void watch();
    /// Reads the type of some files from their content and continues later.
    void findTypes();

    KCoreDirLister m_lister;
    QCollator m_collator;
    QTimer m_typeTimer;
    QFileSystemWatcher m_watcher;
    QTimer m_recheckTimer;
    std::size_t m_nextType = 0;
    std::vector<Entry> m_entries;
    QUrl m_url;
    QString m_error;
    bool m_loading = false;
};
