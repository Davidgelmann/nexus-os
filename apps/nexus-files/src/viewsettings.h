#pragma once

#include "foldermodel.h"

#include <QObject>
#include <QQmlEngine>
#include <QSettings>

/// How folders are shown. The same for all folders, kept for the next start.
class ViewSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool grid READ grid WRITE setGrid NOTIFY changed)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY changed)
    Q_PROPERTY(FolderModel::SortKey sortKey READ sortKey WRITE setSortKey NOTIFY changed)
    Q_PROPERTY(bool descending READ descending WRITE setDescending NOTIFY changed)

public:
    explicit ViewSettings(QObject *parent = nullptr);

    [[nodiscard]] bool grid() const;
    void setGrid(bool grid);
    [[nodiscard]] bool showHidden() const;
    void setShowHidden(bool show);
    [[nodiscard]] FolderModel::SortKey sortKey() const;
    void setSortKey(FolderModel::SortKey key);
    [[nodiscard]] bool descending() const;
    void setDescending(bool descending);

Q_SIGNALS:
    void changed();

private:
    void set(const QString &key, const QVariant &value);

    QSettings m_settings;
};
