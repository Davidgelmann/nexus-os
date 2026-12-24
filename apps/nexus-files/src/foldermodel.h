#pragma once

#include "foldersource.h"

#include <QPersistentModelIndex>
#include <QQmlEngine>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QTimer>
#include <QUrl>

/// One folder for the views: sorted, filtered and with a selection. Folders
/// come first in every order. The selection never contains rows that the filter
/// hides, so nothing invisible can be deleted.
class FolderModel : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(SortKey sortKey READ sortKey WRITE setSortKey NOTIFY sortChanged)
    Q_PROPERTY(bool descending READ descending WRITE setDescending NOTIFY sortChanged)
    /// Files waiting to be moved, which the views show paler.
    Q_PROPERTY(QList<QUrl> cutUrls READ cutUrls WRITE setCutUrls NOTIFY cutUrlsChanged)
    /// The row that the keyboard moves from, or -1.
    Q_PROPERTY(int currentRow READ currentRow NOTIFY currentRowChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    /// "12 items" or "2 selected, 3 MB".
    Q_PROPERTY(QString summary READ summary NOTIFY summaryChanged)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        UrlRole,
        IconRole,
        TypeRole,
        SizeRole,
        ModifiedRole,
        FolderRole,
        LinkRole,
        HiddenRole,
        PictureRole,
        VersionRole,
        SelectedRole,
        CutRole
    };
    Q_ENUM(Role)

    enum class SortKey {
        Name,
        Size,
        Date,
        Type
    };
    Q_ENUM(SortKey)

    explicit FolderModel(QObject *parent = nullptr);

    [[nodiscard]] QUrl url() const { return m_url; }
    void setUrl(const QUrl &url);
    [[nodiscard]] bool loading() const { return m_source->loading(); }
    [[nodiscard]] QString error() const { return m_source->error(); }
    [[nodiscard]] int count() const { return rowCount(); }
    [[nodiscard]] bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool show);
    [[nodiscard]] QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    [[nodiscard]] SortKey sortKey() const { return m_sortKey; }
    void setSortKey(SortKey key);
    [[nodiscard]] bool descending() const { return m_descending; }
    void setDescending(bool descending);
    [[nodiscard]] QList<QUrl> cutUrls() const { return m_cutUrls; }
    void setCutUrls(const QList<QUrl> &urls);
    [[nodiscard]] int currentRow() const { return m_current.isValid() ? m_current.row() : -1; }
    [[nodiscard]] int selectedCount() const { return m_selectedCount; }
    [[nodiscard]] QString summary() const;

    Q_INVOKABLE void refresh() { m_source->refresh(); }

    /// Selects only this row.
    Q_INVOKABLE void select(int row);
    Q_INVOKABLE void toggle(int row);
    /// Selects from the last selected or toggled row to this one. With `keep`
    /// the rest of the selection stays.
    Q_INVOKABLE void selectTo(int row, bool keep);
    /// Moves the keyboard position and leaves the selection alone.
    Q_INVOKABLE void setCurrentRow(int row);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    /// For the selection frame. Rows in `kept` stay selected.
    Q_INVOKABLE void selectRows(const QList<int> &rows, const QList<int> &kept);
    [[nodiscard]] Q_INVOKABLE QList<int> selectedRows() const;
    [[nodiscard]] Q_INVOKABLE QList<QUrl> selectedUrls() const;
    /// Selects these items as soon as they are in the folder.
    Q_INVOKABLE void selectWhenListed(const QList<QUrl> &urls);

    /// Row whose name starts with `text`, searched from `start` and around the
    /// end, or -1.
    [[nodiscard]] Q_INVOKABLE int findPrefix(const QString &text, int start) const;

    [[nodiscard]] Q_INVOKABLE QUrl urlAt(int row) const;
    /// The real name, which can hold characters that `name` does not show.
    [[nodiscard]] Q_INVOKABLE QString fileNameAt(int row) const;
    [[nodiscard]] Q_INVOKABLE bool isFolderAt(int row) const;
    [[nodiscard]] Q_INVOKABLE QString mimeTypeAt(int row) const;

    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void urlChanged();
    void loadingChanged();
    void errorChanged();
    void countChanged();
    void showHiddenChanged();
    void filterChanged();
    void sortChanged();
    void cutUrlsChanged();
    void currentRowChanged();
    /// The user or an operation moved it, so it should be in sight.
    void currentRowSet();
    void selectionChanged();
    void summaryChanged();
    /// The folder shown got this new address.
    void renamed(const QUrl &url);

protected:
    [[nodiscard]] bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
    [[nodiscard]] bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    [[nodiscard]] const FolderSource::Entry *entryAt(int row) const;
    [[nodiscard]] bool isValidRow(int row) const { return row >= 0 && row < rowCount(); }
    void setSelected(int row, bool selected);
    void selectionTouched();
    void deselectHidden();
    void rowsChanged();
    void settle();
    void applyPending();
    void sortAgain();

    FolderSource *m_source;
    QTimer m_settleTimer;
    QUrl m_url;
    QString m_filter;
    bool m_showHidden = false;
    SortKey m_sortKey = SortKey::Name;
    bool m_descending = false;
    QList<QUrl> m_cutUrls;
    QSet<QUrl> m_cutSet;
    QPersistentModelIndex m_current;
    QPersistentModelIndex m_anchor;
    int m_lastCurrentRow = -1;
    bool m_rowsMoved = false;
    int m_selectedCount = 0;
    quint64 m_selectedSize = 0;
    int m_selectedFolders = 0;
    QSet<QUrl> m_pending;
    bool m_pendingFirst = false;
};
