#pragma once

#include "processreader.h"

#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QQmlEngine>
#include <QTimer>

/// The running programs, sorted and filtered, read again every two seconds
/// while `active`. Rows move to their new place instead of being made again, so
/// a view can animate them and keeps its position.
class ProcessModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool ready READ isReady NOTIFY refreshed)
    Q_PROPERTY(int count READ count NOTIFY refreshed)
    /// Text that the name, the user or the PID must contain.
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(bool ownOnly READ ownOnly WRITE setOwnOnly NOTIFY filterChanged)
    Q_PROPERTY(Column sortColumn READ sortColumn NOTIFY sortChanged)
    Q_PROPERTY(bool descending READ isDescending NOTIFY sortChanged)
    /// Row of the selected process, or -1. The selection ends with the process
    /// or when a filter hides it, and never moves on to another one.
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)
    /// Object with pid, startTime, name, own, role (see ProcessRole) and
    /// itself (it is this program), or empty.
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectionChanged)

public:
    enum Column {
        Name,
        User,
        Processor,
        Memory
    };
    Q_ENUM(Column)
    enum Role {
        PidRole = Qt::UserRole + 1,
        NameRole,
        UserRole,
        OwnRole,
        ProcessorRole,
        MemoryRole
    };

    explicit ProcessModel(QObject *parent = nullptr);

    void setProcRoot(const QString &proc) { m_proc = proc; }
    /// Takes in a new list. The timer does this, and tests.
    void setProcesses(const ProcessList &list);

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] bool isActive() const { return m_active; }
    void setActive(bool active);
    [[nodiscard]] bool isReady() const { return m_ready; }
    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }
    [[nodiscard]] QString search() const { return m_search; }
    void setSearch(const QString &search);
    [[nodiscard]] bool ownOnly() const { return m_ownOnly; }
    void setOwnOnly(bool ownOnly);
    [[nodiscard]] Column sortColumn() const { return m_column; }
    [[nodiscard]] bool isDescending() const { return m_descending; }
    [[nodiscard]] int selectedRow() const;
    [[nodiscard]] QVariantMap selected() const;

    /// Sorts by this column, or turns the order around if it already does.
    Q_INVOKABLE void sortBy(ProcessModel::Column column);
    /// Selects a row. -1 selects nothing.
    Q_INVOKABLE void select(int row);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void activeChanged();
    void refreshed();
    void filterChanged();
    void sortChanged();
    void selectionChanged();

private:
    [[nodiscard]] bool isShown(const Process &process) const;
    [[nodiscard]] bool isBefore(const Process &left, const Process &right) const;
    void arrange();

    QString m_proc = QStringLiteral("/proc");
    bool m_active = false;
    bool m_ready = false;
    QString m_search;
    bool m_ownOnly = true;
    Column m_column = Processor;
    bool m_descending = true;
    ProcessList m_all;
    QList<Process> m_rows;
    ProcessKey m_selected;
    QTimer m_timer;
    QFutureWatcher<ProcessList> m_watcher;
};
