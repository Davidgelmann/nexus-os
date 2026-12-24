#pragma once

#include "filesystems.h"
#include "foldercleaner.h"

#include <QFutureWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

/// File systems, disks and the files that can be cleaned up.
class StorageMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// Reads the file systems now and then.
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    /// Objects with device, mountPoint, type, total, available and readOnly.
    Q_PROPERTY(QVariantList fileSystems READ fileSystems NOTIFY fileSystemsChanged)
    /// Objects with name, size, bus, solidState, removable and failing.
    Q_PROPERTY(QVariantList disks READ disks NOTIFY disksChanged)
    /// UDisks2 answered.
    Q_PROPERTY(bool disksKnown READ disksKnown NOTIFY disksChanged)
    /// Everything in it is deleted by emptyCache().
    Q_PROPERTY(QString cacheFolder READ cacheFolder CONSTANT)
    /// Bytes, or -1 while unknown.
    Q_PROPERTY(double cacheSize READ cacheSize NOTIFY cleanupChanged)
    Q_PROPERTY(double trashSize READ trashSize NOTIFY cleanupChanged)
    /// The folder can be emptied without a risk for other files.
    Q_PROPERTY(bool cacheUsable READ cacheUsable NOTIFY cleanupChanged)
    Q_PROPERTY(bool cleaning READ isCleaning NOTIFY cleanupChanged)

public:
    explicit StorageMonitor(QObject *parent = nullptr);

    [[nodiscard]] bool isActive() const { return m_active; }
    void setActive(bool active);
    [[nodiscard]] QVariantList fileSystems() const { return m_fileSystems; }
    [[nodiscard]] QVariantList disks() const { return m_disks; }
    [[nodiscard]] bool disksKnown() const { return m_disksKnown; }
    [[nodiscard]] static QString cacheFolder();
    [[nodiscard]] double cacheSize() const { return m_cacheSize; }
    [[nodiscard]] double trashSize() const { return m_trashSize; }
    [[nodiscard]] bool cacheUsable() const { return m_cacheUsable; }
    [[nodiscard]] bool isCleaning() const { return m_cleaning; }

    /// Asks UDisks2 for the disks.
    Q_INVOKABLE void readDisks();
    /// Counts the cache and the trash. Can take a while.
    Q_INVOKABLE void measure();
    Q_INVOKABLE void emptyCache();
    Q_INVOKABLE void emptyTrash();

Q_SIGNALS:
    void activeChanged();
    void fileSystemsChanged();
    void disksChanged();
    void cleanupChanged();
    /// `failures` files could not be removed.
    void cacheEmptied(double bytes, int failures);
    void trashEmptied();
    void failed(const QString &message);

private Q_SLOTS:
    /// A disk came or went.
    void onDisksChanged();

private:
    void readMounts();
    void measureTrash();
    void setFileSystems(const QList<FileSystem> &fileSystems);

    bool m_active = false;
    QTimer m_timer;
    QTimer m_disksChanged;
    QVariantList m_fileSystems;
    QVariantList m_disks;
    bool m_disksKnown = false;
    double m_cacheSize = -1;
    double m_trashSize = -1;
    /// Until it was measured, nothing speaks against it.
    bool m_cacheUsable = true;
    bool m_cleaning = false;
    QFutureWatcher<QList<FileSystem>> m_mounts;
    QFutureWatcher<FolderResult> m_measured;
    QFutureWatcher<FolderResult> m_emptied;
};
