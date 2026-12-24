#pragma once

#include <QIcon>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QWindow>

/// One tray item of another application, `org.kde.StatusNotifierItem`.
/// Everything it says is untrusted and may be missing.
class StatusNotifierItem : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by TrayModel")

    /// Title for people and assistive technology, never empty.
    Q_PROPERTY(QString title READ title NOTIFY changed)
    /// Plain text, may have several lines.
    Q_PROPERTY(QString tooltip READ tooltip NOTIFY changed)
    /// A QIcon for TrayIcon.
    Q_PROPERTY(QVariant icon READ icon NOTIFY changed)
    /// False when the item asked to be hidden.
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool needsAttention READ needsAttention NOTIFY changed)
    /// The item has no main action, so a click opens the menu.
    Q_PROPERTY(bool isMenu READ isMenu NOTIFY changed)
    Q_PROPERTY(QString menuService READ service CONSTANT)
    /// Object path of the com.canonical.dbusmenu menu, or empty.
    Q_PROPERTY(QString menuPath READ menuPath NOTIFY changed)

public:
    /// `address` is "SERVICE/OBJECT/PATH".
    explicit StatusNotifierItem(const QString &address, QObject *parent = nullptr);

    [[nodiscard]] QString address() const { return m_service + m_path; }
    [[nodiscard]] QString service() const { return m_service; }
    [[nodiscard]] QString title() const;
    [[nodiscard]] QString tooltip() const;
    [[nodiscard]] QVariant icon() const { return m_icon; }
    [[nodiscard]] bool active() const { return m_loaded && status() != QLatin1String("Passive"); }
    [[nodiscard]] bool needsAttention() const { return status() == QLatin1String("NeedsAttention"); }
    [[nodiscard]] bool isMenu() const { return m_values.value(QStringLiteral("ItemIsMenu")).toBool(); }
    [[nodiscard]] QString menuPath() const;

    /// `window` is the panel that was clicked. It lets the application raise
    /// its own window. The position is on the screen, for old applications.
    Q_INVOKABLE void activate(QWindow *window, int x, int y);
    Q_INVOKABLE void secondaryActivate(int x, int y);
    /// Asks the application to show its own menu.
    Q_INVOKABLE void contextMenu(int x, int y);
    Q_INVOKABLE void scroll(int delta, bool horizontal);

    /// Builds an icon from the property IconPixmap: a list of width, height and
    /// ARGB data in network byte order. Bad entries are ignored.
    static QIcon iconFromPixmaps(const QVariantList &pixmaps);
    /// Finds an icon by name, first in the application's own folder.
    static QIcon iconFromName(const QString &name, const QString &themePath);
    struct IconFiles {
        QStringList files;
        int searched = 0; ///< How many files and folders the search looked at.
    };
    /// Files of an icon in the application's folder and below it.
    static IconFiles iconFiles(const QString &name, const QString &folder);
    /// Tooltips may contain simple markup. Returns the text without it.
    static QString plainText(const QString &text);

Q_SIGNALS:
    void changed();
    /// The item does not implement Activate, so its menu is what remains.
    void menuRequested();

private Q_SLOTS:
    // Does not start again, or an application that never rests is never read.
    void scheduleRefresh()
    {
        if (!m_refreshTimer.isActive()) {
            m_refreshTimer.start();
        }
    }

private:
    [[nodiscard]] QString status() const { return m_values.value(QStringLiteral("Status")).toString(); }
    void refresh();
    void applyValues(const QVariantMap &values);
    void sendActivate(int x, int y);
    void send(const QString &method, const QVariantList &arguments);

    QString m_service;
    QString m_path;
    bool m_loaded = false;
    QVariantMap m_values;
    QIcon m_icon;
    // An application often changes several properties at once.
    QTimer m_refreshTimer;
};
