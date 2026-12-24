#pragma once

#include <Solid/SolidNamespace>

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QUrl>

#include <vector>

/// Entries of the sidebar: the user's folders, the trash, and drives that
/// Solid reports.
class PlacesModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        SymbolRole,
        /// Empty for a drive that is not mounted.
        UrlRole,
        DriveRole,
        MountedRole,
        /// Mounting or unmounting is in progress.
        BusyRole,
        /// First drive in the list, where the sidebar starts a new section.
        FirstDriveRole
    };
    Q_ENUM(Role)

    explicit PlacesModel(QObject *parent = nullptr);

    [[nodiscard]] int count() const { return static_cast<int>(m_places.size()); }
    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    /// Entry that contains `url`, the closest one if there are several, or -1.
    [[nodiscard]] Q_INVOKABLE int rowForUrl(const QUrl &url) const;
    /// Asks for this entry. Mounts a drive first. Answers with `opened`.
    Q_INVOKABLE void open(int row);
    /// Unmounts a drive so it can be unplugged, or ejects a disc.
    Q_INVOKABLE void eject(int row);

    /// Whether a drive mounted here belongs in the sidebar. Parts of the
    /// system itself do not.
    [[nodiscard]] static bool isUserMount(const QString &path);

Q_SIGNALS:
    void countChanged();
    void opened(const QUrl &url);
    /// Sent before a drive is unmounted, to leave its folders.
    void aboutToEject(const QUrl &url);
    void ejected(const QString &name);
    void failed(const QString &message);

private:
    struct Place {
        QString name;
        QString symbol;
        QUrl url;
        QString udi;
        bool busy = false;
    };

    void addFolder(int location, const QString &name, const QString &symbol);
    void addDrive(const QString &udi);
    void removeDrive(const QString &udi);
    void updateDrive(const QString &udi);
    void handleSetup(Solid::ErrorType error, const QVariant &details, const QString &udi);
    void handleTeardown(Solid::ErrorType error, const QVariant &details, const QString &udi);
    void setBusy(int row, bool busy);
    [[nodiscard]] int rowForUdi(const QString &udi) const;
    [[nodiscard]] bool isFirstDrive(int row) const;
    void rowChanged(int row);

    std::vector<Place> m_places;
};
