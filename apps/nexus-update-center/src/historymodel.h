#pragma once

#include "aptlog.h"

#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QQmlEngine>

/// What APT installed and removed, newest first. Every row is one run.
class HistoryModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    /// Folder with history.log. Only read, never written.
    Q_PROPERTY(QString directory READ directory WRITE setDirectory NOTIFY directoryChanged)
    /// Shows only runs that changed a package whose name contains this.
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    /// Runs without the filter.
    Q_PROPERTY(int total READ total NOTIFY loadingChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    /// Names of files that could not be read.
    Q_PROPERTY(QStringList unreadable READ unreadable NOTIFY loadingChanged)

public:
    enum Role {
        /// "2026-12-23", also the section.
        DayRole = Qt::UserRole + 1,
        TimeRole,
        CommandRole,
        ErrorRole,
        CompletedRole,
        /// { installed, updated, removed, other }
        CountsRole,
        /// { action, name, oldVersion, newVersion }. Only the packages that match
        /// the filter.
        ChangesRole,
    };

    explicit HistoryModel(QObject *parent = nullptr);
    ~HistoryModel() override;

    [[nodiscard]] QString directory() const { return m_directory; }
    void setDirectory(const QString &directory);
    [[nodiscard]] QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    [[nodiscard]] bool loading() const { return m_watcher.isRunning(); }
    [[nodiscard]] int total() const { return static_cast<int>(m_result.entries.size()); }
    [[nodiscard]] int count() const { return static_cast<int>(m_visible.size()); }
    [[nodiscard]] QStringList unreadable() const { return m_result.unreadable; }

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    /// Reads the files again in a worker thread.
    Q_INVOKABLE void reload();

Q_SIGNALS:
    void directoryChanged();
    void filterChanged();
    void loadingChanged();
    void countChanged();

private:
    void applyFilter();
    [[nodiscard]] bool matches(const PackageChange &change) const;

    QString m_directory;
    QString m_filter;
    HistoryResult m_result;
    QList<qsizetype> m_visible;
    QFutureWatcher<HistoryResult> m_watcher;
};
